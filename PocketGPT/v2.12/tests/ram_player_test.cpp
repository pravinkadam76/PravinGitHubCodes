#define POCKETGPT_RAM_HOST_TEST 1
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <map>
#include <string>
#include <thread>
#include <mutex>
#include <memory>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <cstring>
using i2s_port_t=int;
using TaskHandle_t=void*;
using SemaphoreHandle_t=std::mutex*;
constexpr int pdPASS=1,ESP_OK=0;
constexpr unsigned portMAX_DELAY=0xffffffffU;
#define pdMS_TO_TICKS(x) (x)
uint32_t millis(){
  static auto start=std::chrono::steady_clock::now();
  return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count());
}
void vTaskDelay(unsigned ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms?ms:1));}
int xTaskCreate(void(*fn)(void*),const char*,uint32_t,void *arg,unsigned,TaskHandle_t *h){
  *h=reinterpret_cast<void*>(1);std::thread([=](){fn(arg);}).detach();return pdPASS;
}
void vTaskDelete(void*){}
uint32_t uxTaskGetStackHighWaterMark(void*){return 4000;}
static std::vector<int16_t> wire;
static std::atomic<bool> failI2S{false};
static std::atomic<size_t> wireBytes{0};
int i2s_write(i2s_port_t,const void* buf,size_t n,size_t *w,unsigned){
  if(failI2S.load()){*w=0;return -1;}
  const int16_t* start=(const int16_t*)buf;wire.insert(wire.end(),start,start+n/2);
  *w=n;wireBytes.fetch_add(n);
  // Accelerated playback; deliberately allow producer/consumer scheduling.
  std::this_thread::sleep_for(std::chrono::milliseconds(1));return ESP_OK;
}

#define MALLOC_CAP_8BIT 0
struct {size_t available=161360; size_t getFreeHeap(){return available;}} ESP;
size_t heap_caps_get_largest_free_block(int){return 77812;}
#include "../PocketGPT/ram_player.h"
using namespace RamAudio;
static int16_t mono[512],stereo[1024];
template<class F> void waitFor(F f){
  uint32_t t=millis();while(!f()&&millis()-t<8000)vTaskDelay(2);
  assert(f());
}
int main(){
  Player p;
  uint8_t scratch[5*PAGE]={};
  auto start=[&](){wire.clear();assert(p.begin(0,mono,stereo,75,scratch,scratch+PAGE,scratch+3*PAGE));};
  auto join=[&](){waitFor([&](){return p.finished();});assert(p.release());};
  std::vector<uint8_t> pcm(24*48000+2);
  start();
  assert(!p.append(pcm.data(),1));
  size_t gate=p.startMs()*48;
  assert(gate==76800);
  assert(p.append(pcm.data(),gate-2));vTaskDelay(25);assert(!p.started());
  assert(p.append(pcm.data(),2));
  waitFor([&](){return p.rebufferCount()>0;});
  assert(p.bytesPlayed()==gate);
  assert(p.append(pcm.data(),20*960));vTaskDelay(25);assert(p.bytesPlayed()==gate);
  assert(p.append(pcm.data(),40*960));
  waitFor([&](){return p.bytesPlayed()==gate+60*960;});
  assert(p.append(pcm.data(),102));assert(p.finishInput());join();
  assert(!p.failed()&&p.bytesPlayed()==gate+60*960+102);
  start();assert(p.append(pcm.data(),2));assert(p.finishInput());join();
  assert(p.bytesPlayed()==2);
  // Match a continuous reference through all ring wraps, arbitrary fragments,
  // and a final block containing an odd number of samples.
  start();std::vector<int16_t> reference;
  Ima enc;int x0=0,y0=0;size_t total=24*48000-26;
  for(size_t i=0;i<total;i+=2){
    int16_t sample=(int16_t)((i*13)%28000-14000);
    pcm[i]=sample&255;pcm[i+1]=uint16_t(sample)>>8;
    enc.encode(sample);
    int x=enc.predictor,y=x-x0+y0*995/1000;x0=x;y0=y;
    int16_t out=std::max(-32768,std::min(32767,y))*75/100;
    reference.push_back(out);reference.push_back(out);
  }
  for(size_t sent=0;sent<total;){
    size_t n=std::min(size_t(2+sent%766),total-sent);
    assert(p.append(&pcm[sent],n));sent+=n;
  }
  assert(p.finishInput());join();
  assert(!p.failed()&&wire==reference&&p.bytesPlayed()==total&&p.peakBacklog()<=MAX_PAGES*PER_PAGE);
  start();assert(p.append(pcm.data(),100));p.cancel();join();assert(wire.empty());
  ESP.available=111000;start();assert(p.capacityMs()==800&&p.startMs()==640);
  assert(p.append(pcm.data(),960*100));assert(p.finishInput());join();
  assert(p.bytesPlayed()==960*100 && p.peakBacklog()<=40);
  failI2S=true;start();assert(p.append(pcm.data(),100));assert(p.finishInput());join();
  assert(p.failed()&&!p.bytesPlayed());
  puts("RAM worker passed startup, starvation/refill, short tail, multi-wrap PCM reference, cancellation and I2S error.");
}
