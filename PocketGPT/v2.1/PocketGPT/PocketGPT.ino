/* PocketGPT v2.1 Standalone - original M5Stack ATOM Echo.
 * Arduino ESP32 core 2.0.17; direct authenticated TLS WebSocket.
 * No gateway. Private prototype: key remains extractable from flash.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <Adafruit_NeoPixel.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <driver/i2s.h>
#include <mbedtls/base64.h>
#include <time.h>
#include "config.h"
#include "trust_roots.h"
#include "setup_portal.h"
constexpr int BUTTON=39, LED=27, BCLK=19, WS=33, DOUT=22, DIN=23;
constexpr uint32_t MAX_RECORD=16000*2*12, MIN_RECORD=8000;
constexpr i2s_port_t PORT=I2S_NUM_0;
const char *RECORD_FILE="/pocket.pcm";
Adafruit_NeoPixel pixel(1, LED, NEO_GRB+NEO_KHZ800);
bool i2sActive=false, fsReady=false;

int16_t mono[512], stereo[1024];

void color(uint8_t r,uint8_t g,uint8_t b) { pixel.setPixelColor(0,pixel.Color(r,g,b)); pixel.show(); }
void errorFlash(const char *message) {
  Serial.println(message);
  for(int i=0;i<3;i++){ color(255,0,0); delay(180); color(0,0,0); delay(140); }
}
void stopAudio(){
  if(i2sActive){ i2s_driver_uninstall(PORT); i2sActive=false; }
  pinMode(DOUT,OUTPUT); digitalWrite(DOUT,LOW);
}
bool startAudio(bool mic){
  stopAudio();
  i2s_config_t c={};
  c.mode=(i2s_mode_t)(I2S_MODE_MASTER | (mic?(I2S_MODE_RX|I2S_MODE_PDM):I2S_MODE_TX));
  c.sample_rate=mic?16000:24000;
  c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format=mic?I2S_CHANNEL_FMT_ONLY_RIGHT:I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;
  c.dma_buf_count=6; c.dma_buf_len=256;
  c.use_apll=false; c.tx_desc_auto_clear=!mic;
  if(i2s_driver_install(PORT,&c,0,nullptr)!=ESP_OK) return false;
  i2sActive=true;
  i2s_pin_config_t p={};
  p.mck_io_num=I2S_PIN_NO_CHANGE;
  p.bck_io_num=mic?I2S_PIN_NO_CHANGE:BCLK;
  p.ws_io_num=WS;
  p.data_out_num=mic?I2S_PIN_NO_CHANGE:DOUT;
  p.data_in_num=mic?DIN:I2S_PIN_NO_CHANGE;
  if(i2s_set_pin(PORT,&p)!=ESP_OK || i2s_set_clk(PORT,c.sample_rate,I2S_BITS_PER_SAMPLE_16BIT,mic?I2S_CHANNEL_MONO:I2S_CHANNEL_STEREO)!=ESP_OK){ stopAudio(); return false; }
  if(!mic) i2s_zero_dma_buffer(PORT);
  return true;
}
int16_t clamp16(int32_t v){return (int16_t)(v>32767?32767:(v< -32768?-32768:v));}

// 18 seconds of 24kHz mono PCM; bounded flash storage, no PSRAM required.
constexpr size_t MAX_REPLY=18*24000*2;
constexpr size_t MAX_EVENT=48*1024;
const char *REPLY_FILE="/reply.pcm";
WebSocketsClient ws;
String headers, fragments;
File reply;
size_t replyBytes=0;
bool socketUp=false, ready=false, failed=false, done=false, receiving=false;
bool truncated=false, fragmenting=false, committed=false;
uint32_t sessionStarted=0, turns=0;
static uint8_t decoded[12288];
static int16_t upsampled[768];
static unsigned char encoded[2052];
static char eventOut[2150];

bool sendEvent(const char *s){
  if(!socketUp || !ws.sendTXT(s)){failed=true;return false;}
  return true;
}
void handleEvent(uint8_t *data,size_t len){
  // Filter all irrelevant fields; writable input allows zero-copy parsing.
  StaticJsonDocument<256> filter;
  filter["type"]=true; filter["delta"]=true;
  filter["response"]["status"]=true; filter["error"]["code"]=true;
  // Transcript deltas may be parsed but are not logged or played.
  StaticJsonDocument<768> doc;
  if(deserializeJson(doc,(char*)data,len,DeserializationOption::Filter(filter))){
    failed=true; Serial.println("Invalid or oversized API event"); return;
  }
  const char *type=doc["type"]|"";
  if(!strcmp(type,"session.updated")){ready=true;return;}
  if(!strcmp(type,"input_audio_buffer.committed")){committed=true;return;}
  if(!strcmp(type,"error")){
    Serial.printf("API error code: %s\n",doc["error"]["code"]|"unknown");
    failed=true;return;
  }
  if(!receiving)return;
  if(!strcmp(type,"response.output_audio.delta")){
    const char *b64=doc["delta"]|""; size_t n=0;
    if(mbedtls_base64_decode(decoded,sizeof(decoded),&n,(const unsigned char*)b64,strlen(b64)) || (n&1)){
      failed=true;Serial.println("Audio delta decode error");return;
    }
    size_t keep=min(n,MAX_REPLY-replyBytes);
    if(keep && reply.write(decoded,keep)!=keep){failed=true;return;}
    replyBytes+=keep; if(keep<n)truncated=true;
  } else if(!strcmp(type,"response.done")){
    const char *status=doc["response"]["status"]|"unknown";
    if(strcmp(status,"completed") && strcmp(status,"incomplete")){failed=true;}
    if(!strcmp(status,"incomplete"))truncated=true;
    done=true;
  }
}
void onSocket(WStype_t type,uint8_t *data,size_t len){
  switch(type){
    case WStype_CONNECTED: socketUp=true;ready=false;sessionStarted=millis();break;
    case WStype_DISCONNECTED: if(receiving)failed=true; socketUp=false;ready=false;fragmenting=false;fragments="";break;
    case WStype_TEXT: handleEvent(data,len);break;
    case WStype_FRAGMENT_TEXT_START:
      fragments=""; fragmenting=true;
      if(len>MAX_EVENT || !fragments.concat((const char*)data,len)){failed=true;fragmenting=false;}break;
    case WStype_FRAGMENT: case WStype_FRAGMENT_FIN:
      if(fragmenting){
        if(len>MAX_EVENT-fragments.length() || !fragments.concat((const char*)data,len)){failed=true;fragmenting=false;fragments="";break;}
        if(type==WStype_FRAGMENT_FIN){handleEvent((uint8_t*)&fragments[0],fragments.length());fragmenting=false;fragments="";}
      }break;
    case WStype_ERROR: failed=true;break;
    default:break;
  }
}
void closeSession(){ws.disconnect();socketUp=false;ready=false;receiving=false;}
bool waitFor(bool &flag,uint32_t timeout){
  uint32_t start=millis();
  while(!flag && !failed && millis()-start<timeout && WiFi.status()==WL_CONNECTED){ws.loop();delay(1);}
  return flag && !failed;
}
bool ensureSession(){
  if(socketUp && ready && !failed && millis()-sessionStarted<40UL*60*1000)return true;
  closeSession(); failed=false;
  // A valid clock is required for certificate expiry verification.
  if(time(nullptr)<1700000000){configTime(0,0,"pool.ntp.org","time.google.com");uint32_t t=millis();while(time(nullptr)<1700000000 && millis()-t<15000)delay(100);}
  if(time(nullptr)<1700000000){Serial.println("NTP failed; TLS not attempted");return false;}
  headers=String("Authorization: Bearer ")+Provision::settings.apiKey+"\r\n";
  ws.beginSslWithCA("api.openai.com",443,"/v1/realtime?model=" OPENAI_MODEL,TRUST_ROOTS,"");
  ws.setExtraHeaders(headers.c_str());
  ws.setReconnectInterval(5000);
  if(!waitFor(socketUp,20000))return false;
  const char *session=R"JSON({"type":"session.update","session":{"type":"realtime","output_modalities":["audio"],"instructions":"You are PocketGPT, a helpful private voice assistant for )JSON" OWNER_NAME R"JSON(. Reply in the language spoken by the user, including English, Hindi or Marathi. Keep replies under 35 words unless essential. Be accurate, do not pretend to have live web access. You are speaking using an AI-generated voice.","audio":{"input":{"format":{"type":"audio/pcm","rate":24000},"turn_detection":null},"output":{"format":{"type":"audio/pcm","rate":24000},"voice":")JSON" OPENAI_VOICE R"JSON("}},"max_output_tokens":400}})JSON";
  return sendEvent(session) && waitFor(ready,15000);
}

bool recordQuestion(){
  LittleFS.remove(RECORD_FILE);
  File f=LittleFS.open(RECORD_FILE,"w");
  if(!f || !startAudio(true)){if(f)f.close();return false;}
  color(0,0,255);uint32_t total=0,start=millis();bool ok=true;
  while(digitalRead(BUTTON)==LOW && total<MAX_RECORD && millis()-start<12500){
    size_t got=0;size_t want=min((uint32_t)sizeof(mono),MAX_RECORD-total);
    if(i2s_read(PORT,mono,want,&got,pdMS_TO_TICKS(100))!=ESP_OK){ok=false;break;}
    got &= ~((size_t)1);
    for(size_t j=0;j<got/2;j++)mono[j]=clamp16((int32_t)mono[j]*MIC_GAIN);
    if(got && f.write((uint8_t*)mono,got)!=got){ok=false;break;}
    total+=got;
    // Network is serviced after recording so TLS delays cannot break microphone timing.
  }
  f.close();stopAudio();
  if(total>=MAX_RECORD)color(255,110,0);
  while(digitalRead(BUTTON)==LOW)delay(15);
  Serial.printf("Recorded %lu bytes\n",(unsigned long)total);
  return ok && total>=MIN_RECORD;
}
// 16k -> 24k: linear interpolation, using one look-ahead sample across blocks.
bool uploadRecording(){
  File f=LittleFS.open(RECORD_FILE,"r");if(!f)return false;
  size_t pos=0, available=0;
  auto nextSample=[&](int16_t &v)->bool{
    if(pos>=available){available=f.read((uint8_t*)mono,sizeof(mono))/2;pos=0;}
    if(!available)return false;
    v=mono[pos++];return true;
  };
  int16_t a=0,b=0,c=0;bool haveA=nextSample(a);
  size_t count=0;bool ok=haveA;
  while(ok && haveA){
    if(!nextSample(b)){b=a;haveA=false;} // final odd sample
    else if(!nextSample(c)){c=b;haveA=false;}
    else haveA=true;
    upsampled[count++]=a;
    upsampled[count++]=(int16_t)(((int32_t)a+2*(int32_t)b)/3);
    upsampled[count++]=(int16_t)((2*(int32_t)b+(int32_t)c)/3);
    a=c;
    if(count==768 || !haveA){
      size_t out=0;
      if(mbedtls_base64_encode(encoded,sizeof(encoded),&out,(uint8_t*)upsampled,count*2)){ok=false;break;}
      int n=snprintf(eventOut,sizeof(eventOut),"{\"type\":\"input_audio_buffer.append\",\"audio\":\"%.*s\"}",(int)out,(const char*)encoded);
      if(n<=0 || n>=(int)sizeof(eventOut) || !sendEvent(eventOut)){ok=false;break;}
      count=0;ws.loop();delay(1);if(failed || !socketUp)ok=false;
    }
  }
  f.close();return ok;
}
bool playback(){
  File f=LittleFS.open(REPLY_FILE,"r");if(!f || !startAudio(false)){if(f)f.close();return false;}
  color(145,0,200);bool ok=true;
  while(f.available()){
    size_t n=f.read((uint8_t*)mono,sizeof(mono));if(!n || (n&1)){ok=false;break;}
    for(size_t j=0;j<n/2;j++){int16_t s=clamp16((int32_t)mono[j]*SPEAKER_PERCENT/100);stereo[j*2]=stereo[j*2+1]=s;}
    size_t w=0;if(i2s_write(PORT,stereo,n*2,&w,pdMS_TO_TICKS(1000))!=ESP_OK || w!=n*2){ok=false;break;}
  }
  memset(stereo,0,sizeof(stereo));for(int k=0;k<3;k++){size_t w=0;i2s_write(PORT,stereo,sizeof(stereo),&w,pdMS_TO_TICKS(100));}
  delay(100);stopAudio();f.close();return ok;
}
bool askOpenAI(){
  color(255,110,0);
  if(!ensureSession())return false;
  if(!sendEvent("{\"type\":\"input_audio_buffer.clear\"}") || !uploadRecording())return false;
  LittleFS.remove(RECORD_FILE);
  committed=false;
  if(!sendEvent("{\"type\":\"input_audio_buffer.commit\"}") || !waitFor(committed,15000))return false;
  LittleFS.remove(REPLY_FILE);reply=LittleFS.open(REPLY_FILE,"w");if(!reply)return false;
  replyBytes=0;truncated=false;done=false;receiving=true;
  bool ok=sendEvent("{\"type\":\"response.create\"}") && waitFor(done,90000);
  receiving=false;reply.close();
  if(!ok || !replyBytes)return false;
  if(truncated)Serial.println("Reply reached configured output limit");
  Serial.printf("Received %lu PCM bytes\n",(unsigned long)replyBytes);
  ok=playback();LittleFS.remove(REPLY_FILE);if(truncated)closeSession();return ok;
}
// Setup access is intentionally physical: hold the front button at power-on
// for three seconds. Normal push-to-talk remains unchanged.
bool forceSetupAtBoot(){
  if(digitalRead(BUTTON)!=LOW)return false;
  uint32_t start=millis();
  while(digitalRead(BUTTON)==LOW && millis()-start<3000)delay(20);
  bool force=digitalRead(BUTTON)==LOW;
  if(force){color(255,150,0);while(digitalRead(BUTTON)==LOW)delay(20);}
  return force;
}
bool fallbackUsed=false;
void openSetup(){
  fallbackUsed=true;
  closeSession();stopAudio();color(255,150,0);
  Provision::runPortal();
  if(Provision::configured)Provision::startStation();
  else color(255,0,0);
}
void setup(){
  Serial.begin(115200);pinMode(BUTTON,INPUT);
  pixel.begin();pixel.setBrightness(35);color(0,180,180);stopAudio();
  bool forced=forceSetupAtBoot();
  WiFi.persistent(false);WiFi.mode(WIFI_STA);
  if(!Provision::load()){Provision::configured=false;Provision::setupPassword="";errorFlash("NVS setup storage failed");return;}
  // Setup password is unique per device and printed only in setup mode.
  ws.onEvent(onSocket);
  if(forced || !Provision::configured){openSetup();}
  else {
    Provision::startStation();
    if(!Provision::awaitStation())openSetup();
  }
  fsReady=LittleFS.begin(true);
  if(fsReady){LittleFS.remove(RECORD_FILE);LittleFS.remove(REPLY_FILE);fsReady=LittleFS.totalBytes()>=MAX_REPLY+65536;}
  if(!fsReady){errorFlash("LittleFS unavailable or partition too small");return;}
  Serial.println("PocketGPT v2.1: hold button to speak when green; hold at power-on for setup.");
}
void loop(){
  static uint32_t reconnectAt=0,disconnectedAt=0;
  if(!Provision::configured){
    color(255,0,0);
    if(Provision::setupPassword.length()==16 && digitalRead(BUTTON)==LOW){while(digitalRead(BUTTON)==LOW)delay(20);openSetup();}
    delay(100);return;
  }
  if(!fsReady || turns>=MAX_TURNS_PER_BOOT){color(255,0,0);delay(500);return;}
  if(WiFi.status()!=WL_CONNECTED){
    if(socketUp)closeSession();color(0,180,180);
    if(!disconnectedAt)disconnectedAt=millis();
    if(!fallbackUsed && millis()-disconnectedAt>=45000){fallbackUsed=true;openSetup();}
    if(millis()-reconnectAt>15000){reconnectAt=millis();WiFi.reconnect();}delay(50);return;
  }
  disconnectedAt=0;fallbackUsed=false;
  if(socketUp){ws.loop();if(failed || !socketUp || millis()-sessionStarted>40UL*60*1000)closeSession();}
  color(0,180,0);
  if(digitalRead(BUTTON)==LOW){delay(35);if(digitalRead(BUTTON)==LOW){
    if(recordQuestion()){
      ++turns;if(!askOpenAI()){closeSession();errorFlash("OpenAI request failed; check serial diagnostics");}
    }else errorFlash("Recording too short or failed");
    LittleFS.remove(RECORD_FILE);LittleFS.remove(REPLY_FILE);
  }}
  delay(15);
}
