"""Host harness for the actual sketch playback functions (no ESP32 SDK).
The harness mocks time, I2S, LittleFS, OLED and WebSocket events; it does not
claim target compilation or real network/audio timing. Run with Python 3 + g++.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
sketch = (root / "PocketGPT/PocketGPT.ino").read_text()
def part(start, end):
    return sketch[sketch.index(start):sketch.index(end, sketch.index(start))]
prefix = r'''
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <vector>
#include <algorithm>
#include <thread>
#include <atomic>
#include <chrono>
#define POCKETGPT_RAM_HOST_TEST 1
using TaskHandle_t=void*;
using i2s_port_t=int;
constexpr int pdPASS=1;
std::thread worker;
bool taskFail=false;
int xTaskCreate(void (*fn)(void*),const char*,uint32_t,void *arg,unsigned,TaskHandle_t *out){
  if(taskFail)return 0;
  if(worker.joinable())worker.join();
  *out=(void*)1;worker=std::thread(fn,arg);return pdPASS;
}
void vTaskDelay(unsigned){std::this_thread::sleep_for(std::chrono::microseconds(100));}
void vTaskDelete(void*){}
uint32_t uxTaskGetStackHighWaterMark(void*){return 4000;}
#define ENABLE_STREAMING_PLAYBACK 1
#define MALLOC_CAP_8BIT 0
#define ESP_OK 0
#define pdMS_TO_TICKS(x) (x)
#define WL_CONNECTED 3
static const int PORT=0;
bool fsReady=true;
static const char *REPLY_FILE="/reply.pcm", *RECORD_FILE="/pocket.pcm";
static std::atomic<uint32_t> now{1}; uint32_t millis(){return now;}
void delay(unsigned t){now+=t;vTaskDelay(1);}
struct {void println(const char*){} template<class... Args> void printf(const char*,Args...){} } Serial;
size_t heap=180*1024,largestBlock=110580;
extern bool i2sActive;
struct {size_t getFreeHeap(){return heap-(i2sActive?6000:0);}void restart(){assert(false);}} ESP;
size_t heap_caps_get_largest_free_block(int){return largestBlock-(i2sActive?6000:0);}
namespace Provision { struct {uint8_t volume=75;} prefs; }
namespace OLED {enum class Mode{Speaking,Thinking}; void set(Mode){} void immediate(Mode){} void samples(int16_t*,size_t,size_t=1){} void tick(){} }
struct {int status(){return WL_CONNECTED;}} WiFi;
int16_t mono[512], stereo[1024];
int16_t clamp16(int32_t v){return int16_t(v>32767?32767:v< -32768?-32768:v);}
std::atomic<bool> done{false}; bool i2sActive=false, failed=false, truncated=false, receiving=false, cleared=false, committed=false;
size_t replyBytes=0;
bool sawEarlyWrite=false, failWrite=false;
bool startAudio(bool mic){assert(!mic);i2sActive=true;return true;}
void stopAudio(){i2sActive=false;}
void suspendWake(){}
void color(int,int,int){}
void markStage(const char*){}
bool failStage(const char*){return false;}
int i2s_write(int, const void*, size_t n, size_t *w, int){
  assert(i2sActive);
  if(failWrite){*w=0;return -1;}
  if(!done)sawEarlyWrite=true;
  *w=n;now+=n/96;vTaskDelay(1);
  return 0;
}
std::vector<uint8_t> flash;size_t flashWrites=0;
struct File{
  bool valid=false;size_t pos=0;
  explicit operator bool()const{return valid;}
  size_t write(const uint8_t *data,size_t n){if(!valid)return 0;flashWrites+=n;flash.insert(flash.end(),data,data+n);return n;}
  size_t read(uint8_t *data,size_t n){n=std::min(n,flash.size()-pos);if(n)memcpy(data,flash.data()+pos,n);pos+=n;return n;}
  bool available(){return pos<flash.size();}
  void close(){valid=false;}
};
File reply;
struct {File open(const char*,const char *mode){if(*mode=='w')flash.clear();return File{true,0};}void remove(const char*){flash.clear();}} LittleFS;
bool ensureSession(){return true;}
bool waitFor(bool &flag,uint32_t){flag=true;return true;}
bool uploadRecording(){return true;}
void closeSession(){}
bool sendEvent(const char*){return true;}

#include "ram_player.h"
'''
stream = part("static int16_t upsampled", "bool sendEvent(")
receive = part("bool playback(){", "// Low-amplitude, short, faded")
transport = r'''
struct {
  size_t pos=0,total=60000;
  bool drop=false;
  size_t observedCapacity=0;
  void loop(){
    if(drop){failed=true;return;}
    if(pos==total){done=true;doneAt=millis();return;}
    uint8_t input[768]={};
    size_t n=std::min(sizeof(input),total-pos);
    if(!firstAudioSeen){firstAudioSeen=true;firstAudioAt=millis();observedCapacity=ramPlayer.capacityMs();if(streaming())assert(i2sActive);}
    if(!queueAudio(input,n)){failed=true;return;}
    replyBytes+=n;pos+=n;
    now+=5;
  }
} ws;
'''
main = r'''
int main(){
  questionEndAt=millis();
  ws.total=345600;heap=161360;largestBlock=77812;
  assert(askOpenAI());assert(sawEarlyWrite && bytesPlayed==ws.total && !flashWrites && !i2sActive&&!streaming());
  assert(ws.observedCapacity==3200);
  auto reset=[](){ws.pos=0;failed=false;sawEarlyWrite=false;flashWrites=0;};
  reset();forceBuffered=true;
  assert(askOpenAI());assert(!sawEarlyWrite && flashWrites==ws.total && bytesPlayed==ws.total&&!i2sActive);
  reset();forceBuffered=false;heap=50000;largestBlock=40000;
  assert(askOpenAI());assert(!sawEarlyWrite && flashWrites==ws.total && bytesPlayed==ws.total&&!i2sActive);
  reset();heap=161360;largestBlock=77812;taskFail=true;
  assert(askOpenAI());assert(!sawEarlyWrite && flashWrites==ws.total && bytesPlayed==ws.total&&!i2sActive);
  reset();taskFail=false;failWrite=true;
  assert(!askOpenAI());assert(!streaming()&&!i2sActive&&!flashWrites);
  reset();failWrite=false;ws.drop=true;
  assert(!askOpenAI());assert(!streaming()&&!i2sActive&&!flashWrites);
  reset();ws.drop=false;ws.total=102;
  assert(askOpenAI());assert(bytesPlayed==ws.total&&!streaming()&&!i2sActive&&!flashWrites);
  if(worker.joinable())worker.join();
  puts("Sketch + real RAM player passed 345600-byte turn, manual PCM, low heap, task failure, I2S failure, transport failure and short reply.");
}
'''
with tempfile.TemporaryDirectory() as temp:
    cpp = Path(temp) / "harness.cpp"
    exe = Path(temp) / "harness"
    cpp.write_text(prefix+stream+transport+receive+main)
    subprocess.run(["g++", "-std=c++17", "-pthread", "-O2", "-I"+str(root/"PocketGPT"), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=30)
