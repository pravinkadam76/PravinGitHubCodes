#pragma once
// Small, bounded RFC6455 client using the ESP32 core TLS implementation.
// No insecure TLS fallback; only the expected host/CAs are used.
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <WebSocketsClient.h> // reuse callback event type; keep legacy build selectable
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include <mbedtls/version.h>
#include <esp_system.h>
#include <stdlib.h>
#include "ws_wire.h"

namespace PocketNet {
constexpr uint32_t TCP_TIMEOUT_MS=15000;
constexpr uint32_t TLS_TIMEOUT_S=20;
constexpr uint32_t HEADER_TIMEOUT_MS=15000;
constexpr uint32_t FRAME_TIMEOUT_MS=10000;
constexpr size_t FRAME_LIMIT=48*1024;
static int lastUpgradeStatus=0;
static int lastTlsError=0;

inline bool writeAll(WiFiClientSecure &c,const uint8_t *data,size_t n){
  uint32_t t=millis();size_t done=0;
  while(done<n && millis()-t<FRAME_TIMEOUT_MS){
    if(!c.connected())return false;
    size_t w=c.write(data+done,n-done);
    if(w>n-done)return false;
    if(w)done+=w;else delay(2);
  }
  return done==n;
}
inline bool writeString(WiFiClientSecure &c,const String &s){
  return writeAll(c,(const uint8_t*)s.c_str(),s.length());
}
inline bool readExact(WiFiClientSecure &c,uint8_t *out,size_t n,uint32_t start,uint32_t timeout){
  size_t pos=0;
  while(pos<n && millis()-start<timeout){
    int avail=c.available();
    if(avail>0){
      size_t take=min(n-pos,(size_t)avail);
      int got=c.read(out+pos,take);
      if(got>0)pos+=(size_t)got;
      else if(got<0 && !c.connected())return false;
    }else if(!c.connected())return false;
    else delay(2);
  }
  return pos==n;
}
// Consume each line through CRLF. An absolute deadline covers the entire header.
inline bool readHeaderLine(WiFiClientSecure &c,String &line,uint32_t start){
  line="";uint8_t ch;
  for(size_t i=0;i<2048;i++){
    if(!readExact(c,&ch,1,start,HEADER_TIMEOUT_MS))return false;
    if(ch=='\n'){line.trim();return true;}
    if(ch!='\r' && !line.concat((char)ch))return false;
  }
  return false;
}
inline int httpStatus(const String &line){
  if(!line.startsWith("HTTP/1.1 ") && !line.startsWith("HTTP/1.0 "))return 0;
  if(line.length()<12)return 0;
  for(int i=9;i<12;i++)if(line[i]<'0'||line[i]>'9')return 0;
  int result=line.substring(9,12).toInt();
  return result>=100 && result<=599?result:0;
}
inline bool openTLS(WiFiClientSecure &c,const char *host,uint16_t port,const char *roots){
  lastTlsError=0;lastUpgradeStatus=0;
  Serial.printf("[TLS] Connecting to %s:%u (TCP %lu ms, TLS %lu s)\n",host,port,
    (unsigned long)TCP_TIMEOUT_MS,(unsigned long)TLS_TIMEOUT_S);
  c.setCACert(roots);c.setHandshakeTimeout(TLS_TIMEOUT_S);
  uint32_t start=millis();
  if(!c.connect(host,port,TCP_TIMEOUT_MS)){
    char err[160]={};int code=c.lastError(err,sizeof(err));lastTlsError=code;
    Serial.printf("[TLS] Connect failed after %lu ms, mbedTLS/socket code=%d\n",(unsigned long)(millis()-start),code);
    c.stop();return false;
  }
  c.setTimeout(10); // ESP32 2.x WiFiClientSecure uses seconds
  Serial.printf("[TLS] Certificate-validated TLS established in %lu ms, heap=%lu\n",
     (unsigned long)(millis()-start),(unsigned long)ESP.getFreeHeap());
  return true;
}
inline bool makeKey(char out[25],char accept[29]){
  unsigned char nonce[16],sha[20];size_t n=0;
  for(int i=0;i<16;i+=4){uint32_t r=esp_random();memcpy(nonce+i,&r,4);}
  if(mbedtls_base64_encode((unsigned char*)out,25,&n,nonce,sizeof(nonce)) || n!=24)return false;
  out[24]=0;
  char joined[61];int len=snprintf(joined,sizeof(joined),"%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11",out);
  if(len!=60)return false;
  // Mbed TLS 3 removed the _ret suffix; ESP32 core 2.x ships Mbed TLS 2.x.
  // RFC6455 requires SHA-1 for the WebSocket accept hash, not TLS authentication.
#if MBEDTLS_VERSION_NUMBER >= 0x03000000
  if(mbedtls_sha1((const unsigned char*)joined,60,sha)!=0)return false;
#else
  if(mbedtls_sha1_ret((const unsigned char*)joined,60,sha)!=0)return false;
#endif
  if(mbedtls_base64_encode((unsigned char*)accept,29,&n,sha,sizeof(sha)) || n!=28)return false;
  accept[28]=0;return true;
}
// Return HTTP code even if the upgrade fails. Validate the RFC6455 accept hash.
inline bool upgrade(WiFiClientSecure &c,const String &host,const String &path,const String &extra){
  char key[25],expected[29];if(!makeKey(key,expected))return false;
  String req;req.reserve(1000+extra.length());
  req+="GET ";req+=path;req+=" HTTP/1.1\r\nHost: ";req+=host;
  req+="\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: ";
  req+=key;req+="\r\n";req+=extra;req+="\r\n";
  Serial.println("[UPGRADE] Sending WebSocket HTTP request");
  if(!writeString(c,req)){Serial.println("[UPGRADE] Request write failed");return false;}
  req=String();String line;uint32_t start=millis();
  if(!readHeaderLine(c,line,start)){Serial.println("[UPGRADE] Timed out waiting for HTTP status");return false;}
  int status=httpStatus(line);lastUpgradeStatus=status;Serial.printf("[UPGRADE] HTTP status=%d\n",status);
  if(status!=101)return false;
  bool hashOK=false,upgradeOK=false,connectionOK=false,complete=false,unsupported=false;
  for(int i=0;i<80;i++){
    if(!readHeaderLine(c,line,start))return false;
    if(!line.length()){complete=true;break;}
    int sep=line.indexOf(':');if(sep<=0)continue;
    String name=line.substring(0,sep),value=line.substring(sep+1);name.toLowerCase();value.trim();
    if(name=="sec-websocket-accept")hashOK=(value==expected);
    else if(name=="upgrade"){value.toLowerCase();upgradeOK=(value=="websocket");}
    else if(name=="connection"){
      value.toLowerCase();
      // parse comma-separated tokens (e.g. keep-alive, Upgrade)
      for(int from=0;from<(int)value.length();){
        int comma=value.indexOf(',',from);if(comma<0)comma=value.length();
        String token=value.substring(from,comma);token.trim();if(token=="upgrade")connectionOK=true;
        from=comma+1;
      }
    } else if(name=="sec-websocket-extensions" && value.length())unsupported=true;
    else if(name=="sec-websocket-protocol" && value.length())unsupported=true; // none requested
  }
  if(!complete || !hashOK || !upgradeOK || !connectionOK || unsupported){
    Serial.println("[UPGRADE] Invalid or unsupported WebSocket response headers");return false;
  }
  Serial.println("[UPGRADE] HTTP 101 and WebSocket accept hash verified");
  return true;
}
// A synchronous client with bounded frame size and no automatic retry of paid turns.
class DirectWebSocket {
  WiFiClientSecure client;
  String host,path,extra;
  const char *roots=nullptr;
  uint16_t port=443;
  bool opened=false,pending=false,fragmented=false;
  void (*cb)(WStype_t,uint8_t*,size_t)=nullptr;
  void notify(WStype_t t,uint8_t *p=nullptr,size_t n=0){if(cb)cb(t,p,n);}
  void fault(const char *why){
    Serial.printf("[DIRECT_WSS] %s\n",why);
    bool was=opened;opened=false;pending=false;fragmented=false;client.stop();
    notify(WStype_ERROR);if(was)notify(WStype_DISCONNECTED);
  }
  bool frame(uint8_t opcode,const uint8_t *payload,size_t n){
    if(!opened || !client.connected())return false;
    uint8_t mask[4],header[14],scratch[1024];uint32_t r=esp_random();memcpy(mask,&r,4);
    // Compact common append/session/control frames into one TLS write.
    // Scratch is temporary; retain original segmented path if allocation fails.
    // Never resend a frame after a failed write (it might have been partial).
    if(n<=4608){
      uint8_t *packed=(uint8_t*)malloc(n+14);
      if(packed){
        size_t length=PocketWire::packClientFrame(packed,n+14,opcode,payload,n,mask);
        bool ok=length && writeAll(client,packed,length);
        free(packed);return ok;
      }
    }
    size_t hdr=PocketWire::clientHeader(header,opcode,n,mask);
    if(!writeAll(client,header,hdr))return false;
    for(size_t offset=0;offset<n;offset+=sizeof(scratch)){
      size_t take=min(sizeof(scratch),n-offset);
      PocketWire::maskPayload(scratch,payload+offset,take,offset,mask);
      if(!writeAll(client,scratch,take))return false;
    }
    return true;
  }
public:
  void onEvent(void (*handler)(WStype_t,uint8_t*,size_t)){cb=handler;}
  void beginSslWithCA(const char *h,uint16_t p,const char *uri,const char *ca,const char *){
    disconnect();host=h;port=p;path=uri;roots=ca;pending=true;
  }
  void setExtraHeaders(const char *header){extra=header;}
  void setReconnectInterval(uint32_t){} // explicit new session on next command only
  void disconnect(){
    bool was=opened;opened=false;pending=false;fragmented=false;client.stop();
    if(was)notify(WStype_DISCONNECTED);
  }
  bool sendTXT(const char *s){return s && frame(1,(const uint8_t*)s,strlen(s));}
  void loop(){
    if(pending){
      pending=false;
      if(!openTLS(client,host.c_str(),port,roots)){fault("TLS connection failed");return;}
      if(!upgrade(client,host,path,extra)){fault("HTTP WebSocket upgrade failed");return;}
      opened=true;notify(WStype_CONNECTED);return;
    }
    if(!opened)return;
    int available=client.available();
    if(available<=0){if(!client.connected())fault("Peer disconnected");return;}
    uint32_t start=millis();uint8_t hdr[2],ext[8];
    if(!readExact(client,hdr,2,start,FRAME_TIMEOUT_MS)){fault("Frame header timeout");return;}
    if(!PocketWire::validServerHeader(hdr[0],hdr[1])){fault("Invalid server frame flags");return;}
    bool fin=hdr[0]&0x80;uint8_t opcode=hdr[0]&15;uint64_t count=hdr[1]&127;
    if(count>=126){
      size_t bytes=count==126?2:8;
      if(!readExact(client,ext,bytes,start,FRAME_TIMEOUT_MS)){fault("Extended length timeout");return;}
      count=PocketWire::networkLength(ext,bytes);
      if((bytes==2 && count<126)||(bytes==8 && count<=65535)){fault("Invalid extended frame length");return;}
    }
    bool control=(opcode&8)!=0;
    if(count>FRAME_LIMIT || (control && (!fin || count>125))){fault("Frame exceeds supported limit");return;}
    size_t n=(size_t)count;uint8_t *data=(uint8_t*)malloc(n+1);
    if(!data){fault("Frame allocation failed");return;}
    if(n && !readExact(client,data,n,start,FRAME_TIMEOUT_MS)){free(data);fault("Frame payload timeout");return;}
    data[n]=0;
    if(opcode==8){ // remote close; acknowledge, then release socket
      Serial.println("[DIRECT_WSS] Peer sent close frame");
      frame(8,data,n);free(data);disconnect();return;
    } else if(opcode==9){if(!frame(10,data,n)){free(data);fault("Pong send failed");return;}}
    else if(opcode==10){} // pong
    else if(opcode==1 && !fragmented){fragmented=!fin;notify(fin?WStype_TEXT:WStype_FRAGMENT_TEXT_START,data,n);}
    else if(opcode==0 && fragmented){fragmented=!fin;notify(fin?WStype_FRAGMENT_FIN:WStype_FRAGMENT,data,n);}
    else {free(data);fault("Unexpected frame opcode/fragment");return;}
    free(data);
  }
};
}
