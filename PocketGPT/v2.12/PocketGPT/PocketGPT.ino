/* PocketGPT v2.12 Standalone — original M5Stack ATOM Echo.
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
#include <math.h>
#include <stdlib.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_arduino_version.h>
#include "preconnect_policy.h"
#include "config.h"
#include "trust_roots.h"
#include "setup_portal.h"
#include "lan_dashboard.h"
#include "direct_ws.h"
#include "oled_sh1106.h"
#include "wake_settings.h"
#include "ram_player.h"
constexpr int BUTTON=39, LED=27, BCLK=19, WS=33, DOUT=22, DIN=23;
constexpr uint32_t MAX_RECORD=16000*2*12, MIN_RECORD=8000;
constexpr i2s_port_t PORT=I2S_NUM_0;
const char *RECORD_FILE="/pocket.pcm";
Adafruit_NeoPixel pixel(1, LED, NEO_GRB+NEO_KHZ800);
bool i2sActive=false, fsReady=false, wakingMic=false;
static WakeCore::Extractor wakeExtractor;
static WakeCore::Segmenter wakeSegment;
static uint32_t wakeLastBlock=0,wakeRetryAt=0,wakeLastLog=0;
static unsigned wakeReadStreak=0;
const char *stage="boot";
uint32_t stageAt=0;
void markStage(const char *name){
  stage=name;stageAt=millis();
  Serial.printf("[%lu ms] [%s] heap=%lu largest=%lu\n",(unsigned long)stageAt,stage,
      (unsigned long)ESP.getFreeHeap(),
      (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}
bool failStage(const char *why){
  Serial.printf("[FAIL] %s after %lu ms: %s\n",stage,(unsigned long)(millis()-stageAt),why);
  return false;
}


int16_t mono[512], stereo[1024];

void color(uint8_t r,uint8_t g,uint8_t b) { // Solid red always has priority while muted, even during speaker tests.
  pixel.setPixelColor(0,MicPrivacy::muted?pixel.Color(255,0,0):pixel.Color(r,g,b));
  pixel.show();
}
void errorFlash(const char *message) {
  Serial.println(message);OLED::immediate(OLED::Mode::Error);
  for(int i=0;i<3;i++){ color(255,0,0); delay(180); color(0,0,0); delay(140); }
}
void stopAudio(){
  wakingMic=false;Wake::diag.micActive=false;
  if(i2sActive){ i2s_driver_uninstall(PORT); i2sActive=false; }
  pinMode(DOUT,OUTPUT); digitalWrite(DOUT,LOW);
}
bool startAudio(bool mic){
  stopAudio();
  if(mic && MicPrivacy::muted)return false;
  i2s_config_t c={};
  c.mode=(i2s_mode_t)(I2S_MODE_MASTER | (mic?(I2S_MODE_RX|I2S_MODE_PDM):I2S_MODE_TX));
  c.sample_rate=mic?16000:24000;
  c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format=mic?I2S_CHANNEL_FMT_ONLY_RIGHT:I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;
  c.dma_buf_count=6; c.dma_buf_len=256;
  c.use_apll=false; c.tx_desc_auto_clear=!mic;
  esp_err_t err=i2s_driver_install(PORT,&c,0,nullptr);
  if(err!=ESP_OK){Serial.printf("[I2S] install: %s\n",esp_err_to_name(err));return false;}
  i2sActive=true;
  i2s_pin_config_t p={};
  p.mck_io_num=I2S_PIN_NO_CHANGE;
  p.bck_io_num=mic?I2S_PIN_NO_CHANGE:BCLK;
  p.ws_io_num=WS;
  p.data_out_num=mic?I2S_PIN_NO_CHANGE:DOUT;
  p.data_in_num=mic?DIN:I2S_PIN_NO_CHANGE;
  err=i2s_set_pin(PORT,&p);
  if(err==ESP_OK)err=i2s_set_clk(PORT,c.sample_rate,I2S_BITS_PER_SAMPLE_16BIT,mic?I2S_CHANNEL_MONO:I2S_CHANNEL_STEREO);
  if(err!=ESP_OK){Serial.printf("[I2S] pin/clock: %s\n",esp_err_to_name(err));stopAudio();return false;}
  if(!mic) i2s_zero_dma_buffer(PORT);
  return true;
}
void suspendWake(){
  if(wakingMic)stopAudio();
  wakeSegment.reset(true);wakeLastBlock=0;wakeReadStreak=0;
}

int16_t clamp16(int32_t v){return (int16_t)(v>32767?32767:(v< -32768?-32768:v));}

// Up to 24 seconds of 24kHz mono PCM; bounded flash storage, no PSRAM required.
constexpr size_t MAX_REPLY=24*24000*2; // largest selectable playback cap
constexpr size_t MAX_EVENT=48*1024;
const char *REPLY_FILE="/reply.pcm";
#if USE_DIRECT_WEBSOCKET
PocketNet::DirectWebSocket ws;
#else
WebSocketsClient ws;
#endif
String headers, fragments;
File reply;
size_t replyBytes=0;
bool socketUp=false, ready=false, failed=false, done=false, receiving=false;
bool truncated=false, fragmenting=false, committed=false, sessionCreated=false, cleared=false;
char lastApiError[101]={};
uint32_t sessionStarted=0, turns=0;
static uint8_t decoded[768]; // decode 1024 base64 chars at a time
// 64ms PCM per upload append (was 32ms): fewer WebSocket/TLS writes.
static int16_t upsampled[1536];
static unsigned char encoded[4100];
static char eventOut[4198];

static_assert(sizeof(upsampled)>=RamAudio::PAGE && sizeof(encoded)>=2*RamAudio::PAGE &&
              sizeof(eventOut)>=2*RamAudio::PAGE, "Upload scratch too small");
static RamAudio::Player ramPlayer;
static bool ramActive=false,forceBuffered=false;
static uint32_t ramUiAt=0,lastDeltaEnd=0,maxDeltaGap=0;
static bool firstAudioSeen=false,firstSpeakerSeen=false;
static uint32_t questionEndAt=0,responseAt=0,firstAudioAt=0,firstSpeakerAt=0,doneAt=0;
static int32_t audioPrevX=0,audioPrevY=0;
static size_t bytesPlayed=0;
static bool streaming(){return ramActive;}
static void initStream(){
  firstAudioSeen=firstSpeakerSeen=false;bytesPlayed=0;
  lastDeltaEnd=maxDeltaGap=0;
  firstAudioAt=firstSpeakerAt=doneAt=0;audioPrevX=audioPrevY=0;
  if(ENABLE_STREAMING_PLAYBACK && !forceBuffered && RamAudio::room(8192) && startAudio(false)){
    if(ramPlayer.begin(PORT,mono,stereo,Provision::prefs.volume,
                       (uint8_t*)&upsampled,encoded,(uint8_t*)&eventOut)){
      if(RamAudio::room()){
        ramActive=true;ramUiAt=0;
        Serial.printf("[AUDIO] RAM ADPCM capacity=%lu ms startup=%lu ms heap=%lu largest=%lu\n",
           (unsigned long)ramPlayer.capacityMs(),(unsigned long)ramPlayer.startMs(),
           (unsigned long)ESP.getFreeHeap(),(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        return;
      }
      ramPlayer.cancel();
      uint32_t cancelAt=millis();
      while(!ramPlayer.finished()&&millis()-cancelAt<5000)delay(1);
      if(!ramPlayer.finished()){Serial.println("[AUDIO] Worker stop timeout");ESP.restart();return;}
      ramPlayer.release();
    }
    stopAudio();
  }
  Serial.println("[AUDIO] Full PCM buffering (selected or insufficient streaming resources)");
}
static bool playPCM(size_t n){
  if(!n||(n&1)||n>sizeof(mono))return false;
  for(size_t j=0;j<n/2;j++){
    int32_t x=mono[j];int32_t y=x-audioPrevX+audioPrevY*995/1000;
    audioPrevX=x;audioPrevY=y;
    int16_t sample=clamp16((int32_t)clamp16(y)*Provision::prefs.volume/100);
    stereo[j*2]=stereo[j*2+1]=sample;
  }
  size_t w=0;
  if(i2s_write(PORT,stereo,n*2,&w,pdMS_TO_TICKS(500))!=ESP_OK||w!=n*2)return false;
  if(!firstSpeakerSeen){
    firstSpeakerSeen=true;firstSpeakerAt=millis();
    Serial.printf("[LATENCY] first speaker data=%lu ms after question end\n",(unsigned long)(firstSpeakerAt-questionEndAt));
  }
  bytesPlayed+=n;OLED::samples(stereo,n/2,2);return true;
}
// The worker owns I2S. Display and logging stay in the main loop.
static bool pumpStream(){
  if(ramActive){
    if(ramPlayer.started()){
      if(!firstSpeakerSeen){
        firstSpeakerSeen=true;firstSpeakerAt=ramPlayer.firstWrite();
        OLED::set(OLED::Mode::Speaking);color(145,0,200);
        Serial.printf("[LATENCY] first speaker data=%lu ms after question end\n",(unsigned long)(firstSpeakerAt-questionEndAt));
      }
      if(millis()-ramUiAt>=90){
        ramUiAt=millis();int16_t waveform[32];ramPlayer.waveform(waveform);
        OLED::samples(waveform,32);
      }
    }
    return !ramPlayer.failed();
  }
  return true;
}
static bool queueAudio(const uint8_t *pcm,size_t n){
  if(ramActive)return ramPlayer.append(pcm,n);
  return reply.write(pcm,n)==n;
}
static void finishSpeaker(){
  if(!i2sActive)return;
  memset(stereo,0,sizeof(stereo));
  for(int k=0;k<3;k++){size_t w=0;i2s_write(PORT,stereo,sizeof(stereo),&w,pdMS_TO_TICKS(100));}
  delay(100);stopAudio();
}

bool sendEvent(const char *s){
  if(!socketUp || !ws.sendTXT(s)){failed=true;return failStage("WebSocket send failed");}
  return true;
}
void handleEvent(uint8_t *data,size_t len){
  if(!data || !len || len>MAX_EVENT){failed=true;failStage("Missing or oversized WebSocket event");return;}
  // Filter all irrelevant fields; writable input allows zero-copy parsing.
  StaticJsonDocument<512> filter;
  filter["type"]=true; filter["delta"]=true;
  filter["response"]["status"]=true; filter["error"]["code"]=true;
  filter["response"]["status_details"]["reason"]=true;
  filter["response"]["status_details"]["error"]["code"]=true;
  // Transcript deltas may be parsed but are not logged or played.
  StaticJsonDocument<1024> doc;
  auto parse=deserializeJson(doc,(char*)data,len,DeserializationOption::Filter(filter),DeserializationOption::NestingLimit(20));
  if(parse){
    failed=true;Serial.printf("[JSON] %s, event bytes=%lu\n",parse.c_str(),(unsigned long)len);return;
  }
  const char *type=doc["type"]|"";
  if(!strcmp(type,"session.created")){sessionCreated=true;Serial.println("[API] session.created");return;}
  if(!strcmp(type,"session.updated")){ready=true;Serial.println("[API] session.updated");return;}
  if(!strcmp(type,"input_audio_buffer.cleared")){cleared=true;Serial.println("[API] audio buffer cleared");return;}
  if(!strcmp(type,"input_audio_buffer.committed")){committed=true;Serial.println("[API] audio buffer committed");return;}
  if(!strcmp(type,"error")){
    snprintf(lastApiError,sizeof(lastApiError),"%.100s",doc["error"]["code"]|"unknown");
    Serial.printf("[API] error code: %s\n",lastApiError);
    if(!strcmp(lastApiError,"model_not_found"))Serial.println("[API] Model unavailable: check project Limits > Model usage; select another allowed Realtime model in the browser.");
    failed=true;return;
  }
  if(!receiving)return;
  if(!strcmp(type,"response.output_audio.delta")){
    const char *b64=doc["delta"]|""; size_t len64=strlen(b64);
    if(!len64 || len64%4){failed=true;failStage("Invalid audio base64 length");return;}
    if(firstAudioSeen){
      uint32_t gap=millis()-lastDeltaEnd;
      if(gap>maxDeltaGap)maxDeltaGap=gap;
    }
    if(!firstAudioSeen){
      firstAudioSeen=true;firstAudioAt=millis();
      Serial.printf("[LATENCY] first PCM=%lu ms after question end, %lu ms after response.create\n",
        (unsigned long)(firstAudioAt-questionEndAt),(unsigned long)(firstAudioAt-responseAt));
    }
    // Decode bounded, 4-aligned chunks instead of allocating a large PCM buffer.
    for(size_t i=0;i<len64;i+=1024){
      size_t take=min((size_t)1024,len64-i),n=0;
      int err=mbedtls_base64_decode(decoded,sizeof(decoded),&n,(const unsigned char*)b64+i,take);
      if(err || (n&1)){failed=true;Serial.printf("[AUDIO] decode error=%d bytes=%lu\n",err,(unsigned long)n);return;}
      size_t cap=responseBytes(Provision::prefs.responseLength);
      size_t remain=cap>replyBytes?cap-replyBytes:0;
      size_t keep=min(n,remain);
      if(keep && !queueAudio(decoded,keep)){failed=true;failStage("Reply queue/storage write failed");return;}
      replyBytes+=keep;if(keep<n)truncated=true;
    }
    lastDeltaEnd=millis();
  } else if(!strcmp(type,"response.created")){
    Serial.println("[API] response.created");
  } else if(!strcmp(type,"response.done")){
    const char *status=doc["response"]["status"]|"unknown";
    Serial.printf("[API] response.done status=%.40s reason=%.80s code=%.100s\n",status,
      doc["response"]["status_details"]["reason"]|"none",
      doc["response"]["status_details"]["error"]["code"]|"none");
    if(strcmp(status,"completed") && strcmp(status,"incomplete")){failed=true;}
    if(!strcmp(status,"incomplete"))truncated=true;
    doneAt=millis();done=true;
    Serial.printf("[LATENCY] response.done=%lu ms after question end\n",(unsigned long)(doneAt-questionEndAt));
  }
}
void onSocket(WStype_t type,uint8_t *data,size_t len){
  switch(type){
    case WStype_CONNECTED:
      socketUp=true;ready=false;sessionCreated=false;sessionStarted=millis();
      Serial.printf("[WSS] Connected; heap=%lu\n",(unsigned long)ESP.getFreeHeap());break;
    case WStype_DISCONNECTED:
      if(socketUp || receiving){failed=true;Serial.println("[WSS] connection closed");}
      socketUp=false;ready=false;sessionCreated=false;fragmenting=false;fragments="";break;
    case WStype_TEXT: handleEvent(data,len);break;
    case WStype_FRAGMENT_TEXT_START:
      fragments=""; fragmenting=true;
      if(len>MAX_EVENT || !fragments.concat((const char*)data,len)){failed=true;fragmenting=false;failStage("Fragment buffer limit/allocation");}break;
    case WStype_FRAGMENT: case WStype_FRAGMENT_FIN:
      if(fragmenting){
        if(len>MAX_EVENT-fragments.length() || !fragments.concat((const char*)data,len)){failed=true;fragmenting=false;fragments="";failStage("Fragment buffer limit/allocation");break;}
        if(type==WStype_FRAGMENT_FIN){handleEvent((uint8_t*)&fragments[0],fragments.length());fragmenting=false;fragments="";}
      }break;
    case WStype_ERROR: failed=true;Serial.println("[WSS] transport/protocol error (payload not logged)");break;
    default:break;
  }
}
void closeSession(){receiving=false;socketUp=false;ws.disconnect();ready=false;sessionCreated=false;fragmenting=false;fragments=String();}
bool waitFor(bool &flag,uint32_t timeout){
  uint32_t start=millis();
  while(!flag && !failed && millis()-start<timeout && WiFi.status()==WL_CONNECTED){ws.loop();OLED::tick();delay(1);}
  if(flag && !failed)return true;
  if(failed)return failStage("API/transport/parse error; see preceding log");
  if(WiFi.status()!=WL_CONNECTED)return failStage("Wi-Fi disconnected");
  return failStage("Timed out waiting for server event");
}
static bool ntpRequested=false;
static uint32_t ntpRequestedAt=0;
static Preconnect::BootPolicy bootWarmup;
static void startClockSync(){
  if(WiFi.status()!=WL_CONNECTED || time(nullptr)>=1700000000)return;
  if(!ntpRequested || millis()-ntpRequestedAt>=30000){
    ntpRequested=true;ntpRequestedAt=millis();
    configTime(0,0,"pool.ntp.org","time.google.com");
    Serial.println("[NTP] Started time synchronization early");
  }
}
static bool sessionReady(){
  return socketUp && ready && !failed && millis()-sessionStarted<40UL*60*1000;
}
bool prepareNetwork(){
  if(WiFi.status()!=WL_CONNECTED)return failStage("Wi-Fi not connected");
  markStage("NTP");
  // A valid clock is required for certificate expiry verification.
  if(time(nullptr)<1700000000){startClockSync();uint32_t t=millis();while(time(nullptr)<1700000000 && millis()-t<15000 && WiFi.status()==WL_CONNECTED){OLED::tick();delay(100);}}
  if(time(nullptr)<1700000000)return failStage("NTP failed; TLS not attempted");
  Serial.printf("[NTP] clock valid; RSSI=%d dBm\n",WiFi.RSSI());
  markStage("DNS");
  IPAddress resolved;
  if(!WiFi.hostByName("api.openai.com",resolved))return failStage("DNS lookup failed");
  Serial.println("[DNS] api.openai.com resolved");
  return true;
}
bool ensureSession(){
  // Poll once before reusing: a remote close may have arrived during recording.
  if(sessionReady()){
    ws.loop();
    if(sessionReady()){Serial.println("[API] Reusing existing session");return true;}
  }
  closeSession(); failed=false;lastApiError[0]=0;
  if(!prepareNetwork())return false;
  markStage("WSS_CONNECT");
  headers=String("Authorization: Bearer ")+Provision::settings.apiKey+"\r\n";
  const char *model=selectedModel(Provision::prefs);
  Serial.printf("[API] Requested model: %s\n",model);
  String uri=String("/v1/realtime?model=")+model;
  ws.beginSslWithCA("api.openai.com",443,uri.c_str(),TRUST_ROOTS,"");
  ws.setExtraHeaders(headers.c_str());
  ws.setReconnectInterval(2500);
  if(!waitFor(socketUp,30000))return false;
  markStage("SESSION_CREATED");
  if(!waitFor(sessionCreated,15000))return false;
  markStage("SESSION_UPDATE");
  // Build the same working v2.3 session schema using validated saved settings.
  // ArduinoJson performs JSON escaping for the user-configurable assistant name.
  const VoiceSettings &p=Provision::prefs;
  String instructions="Your name is ";
  instructions+=p.assistantName;
  instructions+=". You are a helpful private voice assistant for " OWNER_NAME ". Reply in the language spoken by the user, including English, Hindi or Marathi. Keep replies under ";
  instructions+=String(responseWords(p.responseLength));
  instructions+=" words unless essential. Be accurate, do not pretend to have live web access. You are speaking using an AI-generated voice.";
  StaticJsonDocument<1152> event;
  event["type"]="session.update";
  JsonObject sessionObj=event.createNestedObject("session");
  sessionObj["type"]="realtime";
  sessionObj.createNestedArray("output_modalities").add("audio");
  sessionObj["instructions"]=instructions;
  sessionObj["max_output_tokens"]=responseTokens(p.responseLength);
  JsonObject audio=sessionObj.createNestedObject("audio");
  JsonObject input=audio.createNestedObject("input");
  JsonObject inputFormat=input.createNestedObject("format");
  inputFormat["type"]="audio/pcm";inputFormat["rate"]=24000;
  input["turn_detection"]=nullptr;
  JsonObject output=audio.createNestedObject("output");
  JsonObject outputFormat=output.createNestedObject("format");
  outputFormat["type"]="audio/pcm";outputFormat["rate"]=24000;
  output["voice"]=p.voice;
  String session;
  if(event.overflowed() || !session.reserve(measureJson(event)+1))return failStage("Session configuration allocation failed");
  size_t serialized=serializeJson(event,session);
  if(!serialized || serialized!=measureJson(event))return failStage("Session JSON serialization failed");
  if(!sendEvent(session.c_str()) || !waitFor(ready,20000))return false;
  Serial.println("[API] Session ready");
  return true;
}
// Opening a session only: no audio append/commit, no response.create.
// A manual or one-shot boot warmup never runs during wake enrollment/test.
bool preconnectSession(){
  if(!Provision::configured || !fsReady || WiFi.status()!=WL_CONNECTED ||
     Wake::enrolling || Wake::testActive || turns>=MAX_TURNS_PER_BOOT){
    Serial.println("[WARMUP] Not available now; wait for normal idle mode");return false;
  }
  suspendWake();OLED::immediate(OLED::Mode::Thinking,"CONNECTING API");
  color(255,110,0);
  uint32_t begin=millis();
  Serial.println("[WARMUP] Establishing secure session; no audio/generation request");
  bool ok=ensureSession();
  Serial.printf("[WARMUP] %s after %lu ms; %s\n",ok?"READY":"FAILED",
    (unsigned long)(millis()-begin),ok?"next turn can reuse session":"next turn will connect on demand");
  if(!ok){
    if(!strcmp(lastApiError,"model_not_found"))Dashboard::noteModelError();
    closeSession();
  }
  return ok;
}


bool recordQuestion(bool automatic,unsigned background){
  markStage("MIC_RECORD");
  LittleFS.remove(RECORD_FILE);
  File f=LittleFS.open(RECORD_FILE,"w");
  OLED::immediate(OLED::Mode::Listening,automatic?"ASK YOUR QUESTION":"RELEASE TO SEND");
  if(!f || !startAudio(true)){if(f)f.close();return false;}
  color(0,0,255);uint32_t total=0,start=millis();bool ok=true;int32_t peak=0;uint32_t clipped=0;uint64_t absSum=0;
  unsigned voicedFrames=0;uint32_t lastVoice=0;
  unsigned gate=background*3+45;if(gate<150)gate=150;if(gate>3000)gate=3000;
  while((automatic||digitalRead(BUTTON)==LOW) && total<MAX_RECORD && millis()-start<12500){
    if(automatic && ((!voicedFrames && millis()-start>5000) || (voicedFrames && millis()-lastVoice>=1500)))break;
    if(automatic && digitalRead(BUTTON)==LOW){ok=false;break;} // physical cancel

    size_t got=0;size_t want=min((uint32_t)sizeof(mono),MAX_RECORD-total);
    if(i2s_read(PORT,mono,want,&got,pdMS_TO_TICKS(100))!=ESP_OK){ok=false;break;}
    got &= ~((size_t)1);
    if(automatic&&got&&WakeCore::energy(mono,got/2)>gate){++voicedFrames;lastVoice=millis();}
    for(size_t j=0;j<got/2;j++){
      int32_t v=(int32_t)mono[j]*Provision::prefs.micGain;
      if(v>32767 || v< -32768)clipped++;
      mono[j]=clamp16(v);
      int32_t mag=abs((int32_t)mono[j]);if(mag>peak)peak=mag;absSum+=mag;
    }
    if(got && f.write((uint8_t*)mono,got)!=got){ok=false;break;}
    total+=got;OLED::samples(mono,got/2);
    // Network is serviced after recording so TLS delays cannot break microphone timing.
  }
  f.close();stopAudio();
  if(total>=MAX_RECORD)color(255,110,0);
  while(digitalRead(BUTTON)==LOW)delay(15);
  questionEndAt=millis();
  Serial.printf("[MIC] Recorded %lu bytes (%lu ms), peak=%ld mean_abs=%lu clipped=%lu\n",
    (unsigned long)total,(unsigned long)(total/32),(long)peak,
    (unsigned long)(total?absSum/(total/2):0),(unsigned long)clipped);
  if(peak<100)Serial.println("[MIC] Warning: very low signal; check microphone/channel and speak near device");
  return ok && total>=MIN_RECORD && (!automatic||voicedFrames>=8);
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
  size_t count=0;bool ok=haveA;uint32_t sent=0,events=0;
  while(ok && haveA){
    upsampled[count++]=a;
    if(!nextSample(b)){haveA=false;} // final odd sample: floor(N*1.5) output length
    else {
      haveA=nextSample(c);if(!haveA)c=b;
      upsampled[count++]=(int16_t)(((int32_t)a+2*(int32_t)b)/3);
      upsampled[count++]=(int16_t)((2*(int32_t)b+(int32_t)c)/3);
      a=c;
    }
    if(count==sizeof(upsampled)/sizeof(upsampled[0]) || !haveA){
      size_t out=0;
      if(mbedtls_base64_encode(encoded,sizeof(encoded),&out,(uint8_t*)upsampled,count*2)){ok=false;break;}
      int n=snprintf(eventOut,sizeof(eventOut),"{\"type\":\"input_audio_buffer.append\",\"audio\":\"%.*s\"}",(int)out,(const char*)encoded);
      if(n<=0 || n>=(int)sizeof(eventOut) || !sendEvent(eventOut)){ok=false;break;}
      sent+=count*2;events++;
      count=0;ws.loop();delay(1);if(failed || !socketUp)ok=false;
    }
  }
  f.close();Serial.printf("[UPLOAD] PCM24k bytes=%lu events=%lu\n",(unsigned long)sent,(unsigned long)events);
  return ok && sent>0;
}
// Buffered fallback for low heap; same volume and PCM-reactive OLED.
bool playback(){
  markStage("PLAYBACK");
  OLED::immediate(OLED::Mode::Speaking);
  File f=LittleFS.open(REPLY_FILE,"r");if(!f || !startAudio(false)){if(f)f.close();return false;}
  color(145,0,200);bool ok=true;
  while(f.available()){
    size_t n=f.read((uint8_t*)mono,sizeof(mono));if(!n || !playPCM(n)){ok=false;break;}
  }
  finishSpeaker();f.close();return ok && bytesPlayed==replyBytes;
}
// Server completion and playback completion are distinct.
bool receiveAndPlay(){
  responseAt=millis();
  if(!sendEvent("{\"type\":\"response.create\"}"))return false;
  while(!done && !failed && WiFi.status()==WL_CONNECTED && millis()-responseAt<90000){
    ws.loop();
    if(!failed && streaming() && !pumpStream())failed=true;
    OLED::tick();delay(1);
  }
  if(failed)return failStage("API/transport/streaming error; see preceding log");
  if(!done)return failStage("Response timed out or Wi-Fi disconnected");
  if(!replyBytes)return failStage("Server completed without PCM audio");
  if(ramActive){
    if(!ramPlayer.finishInput())return failStage("RAM input finalization failed");
    uint32_t drainAt=millis();
    while(!ramPlayer.finished()&&millis()-drainAt<35000){
      if(!pumpStream())return failStage("RAM playback error");
      OLED::tick();delay(5);
    }
    if(!ramPlayer.finished()||!pumpStream())return failStage("RAM playback drain timeout or I2S error");
    bytesPlayed=ramPlayer.bytesPlayed();
    return bytesPlayed==replyBytes;
  }
  return true;
}
bool askOpenAI(){
  suspendWake();OLED::immediate(OLED::Mode::Thinking);
  color(255,110,0);
  uint32_t phaseAt=millis();
  if(!ensureSession())return false;
  Serial.printf("[LATENCY] session setup/reuse=%lu ms\n",(unsigned long)(millis()-phaseAt));
  markStage("AUDIO_CLEAR");cleared=false;phaseAt=millis();
  if(!sendEvent("{\"type\":\"input_audio_buffer.clear\"}") || !waitFor(cleared,15000))return false;
  Serial.printf("[LATENCY] audio clear=%lu ms\n",(unsigned long)(millis()-phaseAt));
  markStage("AUDIO_UPLOAD");phaseAt=millis();
  if(!uploadRecording())return failStage("Could not send microphone recording");
  Serial.printf("[LATENCY] audio upload=%lu ms\n",(unsigned long)(millis()-phaseAt));
  LittleFS.remove(RECORD_FILE);
  markStage("AUDIO_COMMIT");committed=false;phaseAt=millis();
  if(!sendEvent("{\"type\":\"input_audio_buffer.commit\"}") || !waitFor(committed,20000))return false;
  Serial.printf("[LATENCY] audio commit=%lu ms\n",(unsigned long)(millis()-phaseAt));
  markStage("RESPONSE");
  LittleFS.remove(REPLY_FILE);initStream();
  if(!streaming()){
    reply=LittleFS.open(REPLY_FILE,"w");
    if(!reply)return failStage("Cannot create reply file");
  }
  replyBytes=0;truncated=false;done=false;receiving=true;
  bool ok=receiveAndPlay();
  receiving=false;
  if(reply)reply.close();
  bool wasStreaming=streaming();
  if(ramActive){
    if(!ok)ramPlayer.cancel();
    uint32_t cleanupAt=millis();
    while(!ramPlayer.finished()&&millis()-cleanupAt<5000){pumpStream();delay(10);}
    // Never uninstall I2S or release the queue while the writer task owns it.
    if(!ramPlayer.finished()){
      Serial.println("[AUDIO] Worker stop timeout; restarting safely");ESP.restart();return false;
    }
    bytesPlayed=ramPlayer.bytesPlayed();
    Serial.printf("[RAM] rebuffer=%lu max_delta_gap_ms=%lu max_write_gap_ms=%lu peak_ms=%lu played=%lu stack_watermark=%lu\n",
      (unsigned long)ramPlayer.rebufferCount(),(unsigned long)maxDeltaGap,
      (unsigned long)ramPlayer.maxGapMs(),(unsigned long)ramPlayer.peakBacklog()*20,
      (unsigned long)bytesPlayed,(unsigned long)ramPlayer.stackWatermark());
    ramPlayer.release();ramActive=false;
    if(ok)finishSpeaker();else if(i2sActive)stopAudio();
  }
  if(ok && !wasStreaming)ok=playback();
  LittleFS.remove(REPLY_FILE);
  if(truncated){Serial.println("[API] Reply reached configured output limit");closeSession();}
  if(!ok)return false;
  Serial.printf("[API] Received %lu PCM bytes; played %lu bytes\n",(unsigned long)replyBytes,(unsigned long)bytesPlayed);
  Serial.printf("[LATENCY] Total question-to-playback-end=%lu ms (%s)\n",(unsigned long)(millis()-questionEndAt),wasStreaming?"RAM":"buffered");
  Serial.println("[PASS] Voice turn finished");
  return true;
}
// Low-amplitude, short, faded sine-wave tone. No full-scale square wave/DC/noise.
bool speakerTestAtVolume(uint8_t volume){
  suspendWake();OLED::immediate(OLED::Mode::Speaking,"SPEAKER TEST");
  closeSession();markStage("SPEAKER_TEST");
  if(!startAudio(false)){errorFlash("Speaker I2S start failed");return false;}
  color(145,0,200);bool ok=true;
  for(int offset=0;offset<7200 && ok;offset+=240){
    for(int j=0;j<240;j++){
      int i=offset+j;float env=1.0f;
      if(i<480)env=i/480.0f;else if(i>=6720)env=(7199-i)/480.0f;
      int16_t v=(int16_t)(4200.0f*(volume/100.0f)*env*sinf(6.283185307f*600.0f*i/24000.0f));
      stereo[2*j]=stereo[2*j+1]=v;
    }
    size_t n=0;ok=i2s_write(PORT,stereo,240*4,&n,pdMS_TO_TICKS(500))==ESP_OK && n==240*4;
  }
  memset(stereo,0,sizeof(stereo));
  for(int i=0;i<3;i++){size_t n=0;i2s_write(PORT,stereo,sizeof(stereo),&n,pdMS_TO_TICKS(100));}
  delay(100);stopAudio();
  Serial.println(ok?"[SPEAKER] Tone data sent; confirm it was audible":"[SPEAKER] I2S write failed");
  return ok;
}
void speakerTest(){speakerTestAtVolume(Provision::prefs.volume);}
bool portalSpeakerTest(uint8_t volume){
  bool ok=speakerTestAtVolume(volume);color(255,150,0);return ok;
}
// No generation is requested; the caller returns from STA to the private AP.
String portalApiTest(){
  suspendWake();OLED::immediate(OLED::Mode::Thinking,"API TEST");
  closeSession();PocketNet::lastUpgradeStatus=0;PocketNet::lastTlsError=0;lastApiError[0]=0;
  color(255,110,0);
  bool ok=ensureSession();
  String result;
  if(ok){result="PASS: Realtime session accepted for ";result+=selectedModel(Provision::prefs);result+=" with the selected voice. No inference requested; generation credits are not tested.";}
  else {
    result="FAIL at ";result+=stage;result+=".";
    if(PocketNet::lastUpgradeStatus){result+=" HTTP upgrade status: ";result+=String(PocketNet::lastUpgradeStatus);result+=".";}
    if(PocketNet::lastTlsError){result+=" TLS/socket error: ";result+=String(PocketNet::lastTlsError);result+=".";}
    if(lastApiError[0]){result+=" API code: ";result+=lastApiError;result+=".";}
    if(!strcmp(lastApiError,"model_not_found")){
      result+=" Model ";result+=selectedModel(Provision::prefs);result+=" is unavailable. Check this key's project Model usage settings or select another allowed Realtime model.";
    }else result+=" Check Wi-Fi, API key, model access and billing.";
  }
  closeSession();color(255,150,0);return result;
}
void microphoneTest(){
  if(MicPrivacy::muted){Serial.println("[MIC] Muted. Unmute in the dashboard.");return;}
  suspendWake();OLED::immediate(OLED::Mode::Listening,"MIC TEST");
  closeSession();markStage("MIC_TEST");
  Serial.println("[MIC_TEST] Speak toward the microphone for the next two seconds");
  if(!startAudio(true)){errorFlash("Microphone I2S start failed");return;}
  color(0,0,255);uint32_t start=millis(),samples=0;uint64_t sum=0;int32_t peak=0;bool ok=true;
  while(millis()-start<2000){
    size_t n=0;esp_err_t e=i2s_read(PORT,mono,sizeof(mono),&n,pdMS_TO_TICKS(100));
    if(e!=ESP_OK){ok=false;break;}
    for(size_t i=0;i<n/2;i++){int32_t v=abs((int32_t)mono[i]);if(v>peak)peak=v;sum+=v;samples++;}
  }
  stopAudio();
  Serial.printf("[MIC_TEST] %s samples=%lu raw_peak=%ld mean_abs=%lu (not uploaded)\n",ok?"read finished":"read failed",
    (unsigned long)samples,(long)peak,(unsigned long)(samples?sum/samples:0));
  if(peak<100)Serial.println("[MIC_TEST] Very low signal; repeat close to microphone");
}
// A read-only model-metadata request; no inference or audio is submitted.
// Separate from WSS so we can distinguish HTTPS authentication from upgrade.
void httpsProbe(){
  suspendWake();OLED::immediate(OLED::Mode::Thinking,"HTTPS TEST");
  closeSession();color(255,110,0);
  if(!prepareNetwork()){Serial.println("[HTTPS_TEST] Network preparation failed");return;}
  markStage("HTTPS_TLS");
  WiFiClientSecure probe;
  if(!PocketNet::openTLS(probe,"api.openai.com",443,TRUST_ROOTS)){failStage("HTTPS TLS failed");return;}
  markStage("HTTPS_MODEL_GET");
  String req=String("GET /v1/models/")+selectedModel(Provision::prefs)+" HTTP/1.1\r\nHost: api.openai.com\r\nAuthorization: Bearer ";
  req+=Provision::settings.apiKey;req+="\r\nConnection: close\r\nAccept: application/json\r\n\r\n";
  if(!PocketNet::writeString(probe,req)){probe.stop();failStage("HTTPS request write failed");return;}
  req=String();String line;
  if(!PocketNet::readHeaderLine(probe,line,millis())){probe.stop();failStage("No HTTPS status line");return;}
  int status=PocketNet::httpStatus(line);
  Serial.printf("[HTTPS_TEST] HTTP status=%d\n",status);
  if(status==200)Serial.println("[HTTPS_TEST] Model metadata reachable; no inference/billing test");
  else if(status==401)Serial.println("[HTTPS_TEST] Unauthorized: check API key");
  else if(status==403 || status==404)Serial.println("[HTTPS_TEST] Check model/project permission or endpoint");
  else if(status==429)Serial.println("[HTTPS_TEST] API rate/billing restriction; inspect account");
  else Serial.println("[HTTPS_TEST] Unexpected status; check API/network");
  probe.stop();
}
void serviceSerial(){
  if(!Serial.available())return;
  int cmd=Serial.read();
  if(cmd=='t' || cmd=='T')speakerTest();
  else if(cmd=='b'||cmd=='B'){
    forceBuffered=!forceBuffered;
    Serial.println((forceBuffered||!ENABLE_STREAMING_PLAYBACK)?
      "[AUDIO] Full PCM buffering selected":"[AUDIO] RAM streaming preferred");
  }
  else if(cmd=='m' || cmd=='M')microphoneTest();
  else if(cmd=='p' || cmd=='P')httpsProbe();
  else if(cmd=='c' || cmd=='C'){
    suspendWake();OLED::immediate(OLED::Mode::Thinking,"API TEST");
    closeSession();color(255,110,0);
    if(WiFi.status()!=WL_CONNECTED)Serial.println("[TEST] Wi-Fi not connected");
    else if(ensureSession())Serial.println("[TEST] API session accepted (no audio generated; billing on generation not tested)");
    else Serial.println("[TEST] API connection failed; see stage log");
    closeSession();
  }else if(cmd=='w' || cmd=='W'){
    bootWarmup.cancel();preconnectSession(); // explicit, no generation
  }else if(cmd=='h' || cmd=='H'){
    markStage("HEALTH");Serial.printf("[HEALTH] WiFi=%d RSSI=%d flash=%lu PSRAM=%lu\n",(int)WiFi.status(),WiFi.RSSI(),
       (unsigned long)ESP.getFlashChipSize(),(unsigned long)ESP.getPsramSize());
  }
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
  Dashboard::stop();suspendWake();closeSession();stopAudio();OLED::immediate(OLED::Mode::Setup,"192.168.4.1");color(255,150,0);
  Provision::runPortal(portalSpeakerTest,portalApiTest);
  if(Provision::configured)Provision::startStation();
  else color(255,150,0);
}
void setup(){
  Serial.begin(115200);pinMode(BUTTON,INPUT);
  esp_reset_reason_t reset=esp_reset_reason();
  // Do not auto-connect repeatedly after a panic, watchdog or brownout.
  bootWarmup.arm(PRECONNECT_ON_BOOT && (reset==ESP_RST_POWERON || reset==ESP_RST_EXT || reset==ESP_RST_SW));
  Serial.printf("\n[BOOT] reset_reason=%d esp32_core=%d.%d.%d\n",(int)reset,
    ESP_ARDUINO_VERSION_MAJOR,ESP_ARDUINO_VERSION_MINOR,ESP_ARDUINO_VERSION_PATCH);
  if(ESP_ARDUINO_VERSION_MAJOR!=2 || ESP_ARDUINO_VERSION_MINOR!=0 || ESP_ARDUINO_VERSION_PATCH!=17)
    Serial.println("[BOOT] Warning: known working PDM/legacy I2S requires core 2.0.17.");
  Serial.printf("\nPocketGPT v2.12 | chip=%s rev=%d flash=%lu PSRAM=%lu\n",ESP.getChipModel(),ESP.getChipRevision(),
      (unsigned long)ESP.getFlashChipSize(),(unsigned long)ESP.getPsramSize());
  markStage("BOOT");
  Serial.println(USE_DIRECT_WEBSOCKET?"[TRANSPORT] Direct ESP32 TLS WebSocket":"[TRANSPORT] Legacy WebSockets library");
  MicPrivacy::load();
  Serial.printf("[MIC] %s\n",MicPrivacy::state());
  pixel.begin();pixel.setBrightness(35);color(0,180,180);stopAudio();
  OLED::begin();OLED::immediate(OLED::Mode::Boot);
  bool forced=forceSetupAtBoot();
  WiFi.persistent(false);WiFi.mode(WIFI_STA);
  if(!Provision::load()){Provision::configured=false;Provision::setupPassword="";errorFlash("NVS setup storage failed");return;}
  // Setup password is unique per device and printed only in setup mode.
  Wake::load();
  ws.onEvent(onSocket);
  if(forced || !Provision::configured){openSetup();}
  else {
    Provision::startStation();
    if(!Provision::awaitStation())openSetup();
  }
  startClockSync(); // overlap time synchronization with local startup work
  fsReady=LittleFS.begin(true);
  if(fsReady){
    LittleFS.remove(RECORD_FILE);LittleFS.remove(REPLY_FILE);
    // Remove stale chunks from a v2.10 reset, once at boot.
    for(unsigned k=0;k<47;k++){
      char name[24];snprintf(name,sizeof(name),"/pgchunk%03u.pcm",k);
      if(LittleFS.exists(name))LittleFS.remove(name);
    }
    fsReady=LittleFS.totalBytes()>=MAX_REPLY+65536;
  }
  if(!fsReady){errorFlash("LittleFS unavailable or partition too small");return;}
  Serial.println("PocketGPT v2.12: hold button to speak when green; hold at power-on for setup.");
  Serial.println("Serial commands: p = HTTPS probe, c = API test, w = warm session, t = speaker, m = mic, h = health, b = toggle full buffering.");
  Serial.printf("[FS] total=%lu used=%lu\n",(unsigned long)LittleFS.totalBytes(),(unsigned long)LittleFS.usedBytes());
  Serial.printf("[WAKE] %s\n",Wake::status().c_str());
  Serial.println(Wake::diagnosticsText().c_str());
  Serial.printf("[SETTINGS] model=%s\n",selectedModel(Provision::prefs));
  Serial.printf("[SETTINGS] volume=%u%% mic=%ux voice=%s response cap=%lu s\n",(unsigned)Provision::prefs.volume,
    (unsigned)Provision::prefs.micGain,Provision::prefs.voice,(unsigned long)responseSeconds(Provision::prefs.responseLength));
}
// A short local chime; capture begins only once it has drained. No API call.
bool wakeAcknowledge(){
  suspendWake();OLED::immediate(OLED::Mode::Listening,"ASK AFTER TONE");
  if(!startAudio(false))return false;
  bool ok=true;
  for(unsigned off=0;off<3600 && ok;off+=240){
    for(unsigned j=0;j<240;j++){
      unsigned i=off+j;float env=fminf(1.f,fminf(i/240.f,(3599-i)/240.f));
      int16_t a=(int16_t)(3300.f*(Provision::prefs.volume/100.f)*env*sinf(2*3.14159265f*740*i/24000.f));
      stereo[j*2]=stereo[j*2+1]=a;
    }
    size_t w=0;ok=i2s_write(PORT,stereo,240*4,&w,pdMS_TO_TICKS(500))==ESP_OK&&w==240*4;
  }
  memset(stereo,0,sizeof(stereo));for(int i=0;i<3;i++){size_t w=0;i2s_write(PORT,stereo,sizeof(stereo),&w,pdMS_TO_TICKS(200));}
  delay(90);stopAudio();return ok;
}
// Accumulate partial DMA reads into one exact feature block. Discard only
// actual failed/incomplete blocks, not all normal short reads.
bool readWakeBlock(){
  return WakeCore::readExactBlock((uint8_t*)mono,
    [](uint8_t *dst,size_t want,size_t &got){
      return i2s_read(PORT,dst,want,&got,pdMS_TO_TICKS(55))==ESP_OK;
    },[](){return millis();},[](){delay(1);});
}
void enrollmentSample(){
  suspendWake();closeSession();
  OLED::immediate(OLED::Mode::Enroll,"WAIT FOR BLUE LED");color(255,150,0);
  if(!startAudio(true)){Wake::notice="Microphone unavailable. Try again.";return;}
  WakeCore::Result result=WakeCore::Result::None;uint32_t started=millis();
  bool readyShown=false;
  while(digitalRead(BUTTON)==LOW&&millis()-started<4800){
    if(!readWakeBlock()){result=WakeCore::Result::Rejected;break;}
    result=wakeSegment.feed(mono,wakeExtractor);
    if(!readyShown&&!wakeSegment.calibrating()){
      readyShown=true;OLED::set(OLED::Mode::Enroll,"SAY HEY POCKETGPT");color(0,0,255);
    }
    OLED::tick();
    if(result!=WakeCore::Result::None)break;
  }
  if(result==WakeCore::Result::None)result=wakeSegment.finish();
  stopAudio();while(digitalRead(BUTTON)==LOW)delay(15);
  Wake::checkTimeout();
  if(result==WakeCore::Result::PhraseReady&&Wake::enrolling){
    Serial.printf("[WAKE ENROLL] Captured %u frames (%u ms), noise=%u\n",wakeSegment.phrase.length,wakeSegment.phrase.length*32,wakeSegment.noiseFloor());
    Wake::add(wakeSegment.phrase);
  }else if(Wake::enrolling)Wake::notice="Sample missed: wait for blue LED, say phrase naturally, pause while holding, release.";
  wakeSegment.reset(true);Serial.println(Wake::notice.c_str());
  color(0,180,0);
}
bool detectWake(unsigned &background){
  if(!Wake::wantsMic())return false;
  if(!wakingMic){
    if((int32_t)(millis()-wakeRetryAt)<0)return false;
    if(!startAudio(true)){
      ++Wake::diag.readErrors;wakeRetryAt=millis()+3000;
      Serial.println("[WAKE] Microphone start failed; retry in 3s");return false;
    }
    wakingMic=true;Wake::diag.micActive=true;Wake::diag.calibrating=true;
    wakeSegment.reset(true);wakeLastBlock=millis();wakeReadStreak=0;
  }
  if(millis()-wakeLastBlock>200){++Wake::diag.gaps;wakeSegment.reset(true);}
  if(!readWakeBlock()){
    ++Wake::diag.readErrors;wakeSegment.reset(true);
    if(++wakeReadStreak>=3){
      Serial.println("[WAKE] Repeated microphone read failures; restarting I2S");
      suspendWake();wakeRetryAt=millis()+600;
    }
    return false;
  }
  wakeLastBlock=millis();wakeReadStreak=0;
  auto &d=Wake::diag;
  ++d.blocks;d.level=WakeCore::energy(mono,WakeCore::BLOCK);if(d.level>d.peak)d.peak=d.level;
  WakeCore::Result r=wakeSegment.feed(mono,wakeExtractor);bool hit=false;
  d.noise=wakeSegment.noiseFloor();d.gate=wakeSegment.gate();d.frames=wakeSegment.frames();
  d.calibrating=wakeSegment.calibrating();d.collecting=wakeSegment.collecting();
  if(r==WakeCore::Result::PhraseReady){
    ++d.candidates;d.lastPhraseFrames=wakeSegment.phrase.length;
    d.last=WakeCore::classify(Wake::model,wakeSegment.phrase,Wake::templateCalibration);d.hasScore=true;
    hit=d.last.matched;if(hit){++d.matches;background=wakeSegment.noiseFloor();}
    Serial.printf("[WAKE] Candidate %u frames, scores %.1f/%.1f/%.1f, median %.1f, limit %.1f => %s\n",
      d.lastPhraseFrames,d.last.individual[0],d.last.individual[1],d.last.individual[2],d.last.score,d.last.threshold,hit?"MATCH":"REJECT");
    wakeSegment.reset();
  }else if(r==WakeCore::Result::Rejected){
    if(wakeSegment.rejection()==WakeCore::Reject::TooLong)++d.rejectedLong;
    else ++d.rejectedShort;
    Serial.printf("[WAKE] Segment rejected: %s\n",wakeSegment.rejection()==WakeCore::Reject::TooLong?"overlong/continuous sound; recalibrating":"too short");
    wakeSegment.reset();
  }
  if(millis()-wakeLastLog>=5000){
    wakeLastLog=millis();
    Serial.printf("[WAKE MIC] blocks=%lu level=%u peak=%u noise=%u gate=%u candidates=%lu readErrors=%lu gaps=%lu\n",
      (unsigned long)d.blocks,d.level,d.peak,d.noise,d.gate,(unsigned long)d.candidates,(unsigned long)d.readErrors,(unsigned long)d.gaps);
  }
  return hit;
}
void dashboardChanged(){
  suspendWake();
  if(MicPrivacy::muted){
    color(255,0,0);
    OLED::set(OLED::Mode::Muted,WiFi.localIP().toString().c_str());
  }else color(0,180,0);
  closeSession();
}
void performVoiceTurn(bool automatic,unsigned background){
  if(MicPrivacy::muted)return;
  if(recordQuestion(automatic,background)){
    ++turns;if(!askOpenAI()){
      if(!strcmp(lastApiError,"model_not_found"))Dashboard::noteModelError();
      closeSession();errorFlash("OpenAI request failed; check serial diagnostics");
    }
  }else if(!automatic)errorFlash("Recording too short or failed");
  else Serial.println("[WAKE] No sustained question; no API request made.");
  LittleFS.remove(RECORD_FILE);LittleFS.remove(REPLY_FILE);wakeRetryAt=millis()+1200;
}
void loop(){
  static uint32_t reconnectAt=0,disconnectedAt=0;
  serviceSerial();Wake::checkTimeout();OLED::tick();
  if(!Provision::configured){
    Dashboard::stop();suspendWake();OLED::set(OLED::Mode::Setup,"192.168.4.1");color(255,150,0);
    if(Provision::setupPassword.length()==16 && digitalRead(BUTTON)==LOW){while(digitalRead(BUTTON)==LOW)delay(20);openSetup();}
    delay(100);return;
  }
  if(WiFi.status()!=WL_CONNECTED){
    Dashboard::stop();suspendWake();OLED::set(OLED::Mode::Offline);
    if(socketUp)closeSession();color(0,180,180);
    if(!disconnectedAt)disconnectedAt=millis();
    if(!fallbackUsed && millis()-disconnectedAt>=45000){fallbackUsed=true;openSetup();}
    if(millis()-reconnectAt>15000){reconnectAt=millis();WiFi.reconnect();}delay(50);return;
  }
  disconnectedAt=0;fallbackUsed=false;startClockSync();
  Dashboard::service(fsReady && turns<MAX_TURNS_PER_BOOT,speakerTestAtVolume,portalApiTest,dashboardChanged);
  if(Dashboard::actionPending()){suspendWake();delay(15);return;}
  if(MicPrivacy::blocked(digitalRead(BUTTON)==LOW)){
    if(wakingMic)suspendWake();
    if(MicPrivacy::muted){
      color(255,0,0);
      OLED::set(OLED::Mode::Muted,WiFi.localIP().toString().c_str());
    }else{
      color(255,150,0);OLED::set(OLED::Mode::Idle,"RELEASE BUTTON");
    }
    delay(20);return;
  }
  if(!fsReady || turns>=MAX_TURNS_PER_BOOT){
    suspendWake();OLED::set(OLED::Mode::Error,"STORAGE/TURN LIMIT");
    color((millis()/350)%2?255:0,0,0);delay(100);return;
  }
  if(socketUp){ws.loop();if(failed || !socketUp || millis()-sessionStarted>40UL*60*1000)closeSession();}
  // One startup attempt only. Do not automatically interrupt always-listening
  // after expiry or failures; an ordinary question connects on demand.
  if(bootWarmup.shouldConnect(true,Wake::enrolling||Wake::testActive,
                              digitalRead(BUTTON)==LOW,sessionReady())){
    preconnectSession();return;
  }
  color(0,180,0);
  if(Wake::enrolling){
    suspendWake();char info[22];snprintf(info,sizeof(info),"HOLD BUTTON %u/3",Wake::staged.count+1);
    OLED::set(OLED::Mode::Enroll,info);
    if(digitalRead(BUTTON)==LOW){delay(35);if(digitalRead(BUTTON)==LOW)enrollmentSample();}
    delay(15);return;
  }
  String ip=WiFi.localIP().toString();
  OLED::set(Wake::wantsMic()?OLED::Mode::WakeIdle:OLED::Mode::Idle,Wake::testActive?"LOCAL WAKE TEST":ip.c_str());
  if(digitalRead(BUTTON)==LOW){delay(35);if(digitalRead(BUTTON)==LOW){
    suspendWake();performVoiceTurn(false,65);
  }}
  else if(Wake::wantsMic()){
    unsigned background=65;
    bool testing=Wake::testActive; // a match begun during a local test is never sent to OpenAI
    if(detectWake(background)){
      suspendWake();
      if(testing||Wake::testActive){
        Wake::notice="LOCAL TEST MATCH: phrase recognized. No API request sent.";
        speakerTestAtVolume(Provision::prefs.volume);
        OLED::immediate(OLED::Mode::WakeIdle,"TEST MATCH");delay(650);
        wakeRetryAt=millis()+500;
      }else if(wakeAcknowledge())performVoiceTurn(true,background);
    }
  }else if(wakingMic)suspendWake();
  delay(Wake::wantsMic()?1:15);
}
