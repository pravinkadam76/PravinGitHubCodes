#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <atomic>
#ifndef POCKETGPT_RAM_HOST_TEST
#include <Arduino.h>
#include <driver/i2s.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_heap_caps.h>
#endif
#include <stdlib.h>
#include "ima.h"

namespace RamAudio {
// One producer (WebSocket loop), one consumer (speaker task).
// 20 ms = 480 samples = 240 data bytes, plus 2 bytes for exact sample count.
constexpr uint32_t SAMPLES=480, SLOT=256, PAGE=2048, PER_PAGE=PAGE/SLOT;
constexpr uint32_t BORROWED=5, MAX_PAGES=20, TASK_STACK=6144;
inline bool room(size_t extra=0){
  return ESP.getFreeHeap()>=100*1024+extra &&
         heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)>=60*1024+extra;
}
class Player {
  uint8_t *pages[MAX_PAGES]={};
  uint32_t pageCount=0, capacity=0, startFrames=0, resumeFrames=0;
  Ima encoder;
  TaskHandle_t task=nullptr;
  uint32_t partial=0;
  uint8_t *slot(uint32_t seq){
    uint32_t pos=seq%capacity;
    return pages[pos/PER_PAGE]+(pos%PER_PAGE)*SLOT;
  }
  void freePages(){
    while(pageCount>BORROWED)free(pages[--pageCount]);
    pageCount=capacity=0;
  }
  uint32_t lastWrite=0;
  std::atomic<uint32_t> maxWriteGap{0};
  i2s_port_t port;
  int16_t *mono=nullptr,*stereo=nullptr;
  uint8_t volume=75;
  std::atomic<uint32_t> produced{0},consumed{0},inputDone{0},aborted{0},workerDone{1},
    error{0},firstAt{0},hasFirst{0},played{0},rebuffer{0},maxAhead{0},minStack{0xffffffffU};
  std::atomic<uint32_t> wave[32];
  static void entry(void *self){static_cast<Player*>(self)->run();vTaskDelete(nullptr);}
  bool bad(){return aborted.load()||error.load();}
  static int16_t clip(int32_t v){return (int16_t)(v>32767?32767:(v< -32768?-32768:v));}
  bool sendPCM(size_t n,int32_t &prevX,int32_t &prevY){
    for(size_t j=0;j<n/2;j++){
      int32_t x=mono[j],y=x-prevX+prevY*995/1000;prevX=x;prevY=y;
      int16_t s=clip((int32_t)clip(y)*volume/100);
      stereo[j*2]=stereo[j*2+1]=s;
    }
    size_t w=0;
    if(i2s_write(port,stereo,n*2,&w,pdMS_TO_TICKS(500))!=ESP_OK||w!=n*2)return false;
    uint32_t now=millis();
    if(!hasFirst.load()){firstAt.store(now);hasFirst.store(1);}
    else if(now-lastWrite>maxWriteGap.load())maxWriteGap.store(now-lastWrite);
    lastWrite=now;
    played.fetch_add((uint32_t)n);
    for(size_t i=0;i<32;i++){
      size_t a=i*(n/2)/32,b=(i+1)*(n/2)/32;uint32_t peak=0;
      for(size_t j=a;j<b;j++){int32_t v=stereo[j*2];uint32_t m=v<0?(uint32_t)-v:(uint32_t)v;if(m>peak)peak=m;}
      wave[i].store(peak);
    }
    return true;
  }

  void run(){
    Ima decoder;
    uint32_t index=0;
    bool buffering=true;
    int32_t prevX=0,prevY=0;
    while(!bad()){
      // Observe completion before the final published count.
      bool finished=inputDone.load()!=0;
      uint32_t ahead=produced.load()-index;
      if(!ahead&&finished)break;
      if(!ahead&&!buffering){
        buffering=true;rebuffer.fetch_add(1);
        for(auto &v:wave)v.store(0);
      }
      if(buffering&&!finished&&ahead<(index?resumeFrames:startFrames)){
        vTaskDelay(1);continue;
      }
      buffering=false;
      const uint8_t *frame=slot(index);
      uint32_t count=frame[0]+256U*frame[1];
      if(!count||count>SAMPLES){error.store(1);break;}
      for(uint32_t j=0;j<count;j++)
        mono[j]=decoder.decode((frame[2+j/2]>>((j&1)*4))&15);
      // Producer may reuse the slot. PCM belongs solely to this task.
      consumed.store(++index);
      if(!sendPCM(count*2,prevX,prevY)){error.store(1);break;}
      if(index==1 || !(index%32)){
        uint32_t mark=uxTaskGetStackHighWaterMark(nullptr);
        if(mark<minStack.load())minStack.store(mark);
      }
    }
    workerDone.store(1);
  }
  void publish(){
    uint32_t pos=produced.load();
    uint8_t *frame=slot(pos);
    frame[0]=(uint8_t)partial;frame[1]=(uint8_t)(partial>>8);
    partial=0;
    uint32_t depth=pos+1-consumed.load();
    if(depth>maxAhead.load())maxAhead.store(depth);
    produced.store(pos+1);
  }
public:
  // Upload scratch is idle from audio commit until the end of the turn.
  bool begin(i2s_port_t outputPort,int16_t *m,int16_t *s,uint8_t vol,
             uint8_t *a,uint8_t *b,uint8_t *c){
    if(task||!m||!s||!a||!b||!c||!room(TASK_STACK+1024))return false;
    pages[0]=a;pages[1]=b;pages[2]=b+PAGE;pages[3]=c;pages[4]=c+PAGE;
    pageCount=BORROWED;
    while(pageCount<MAX_PAGES && ESP.getFreeHeap()>100*1024+TASK_STACK+1024+PAGE){
      uint8_t *p=(uint8_t*)malloc(PAGE);
      if(!p)break;
      if(!room(TASK_STACK+1024)){free(p);break;}
      pages[pageCount++]=p;
    }
    capacity=pageCount*PER_PAGE;
    startFrames=capacity*4/5;
    if(startFrames>80)startFrames=80;
    resumeFrames=startFrames>60?60:startFrames;
    encoder=Ima();maxWriteGap.store(0);lastWrite=0;
    port=outputPort;mono=m;stereo=s;volume=vol;
    partial=0;produced.store(0);consumed.store(0);inputDone.store(0);aborted.store(0);
    error.store(0);firstAt.store(0);hasFirst.store(0);played.store(0);
    rebuffer.store(0);maxAhead.store(0);minStack.store(0xffffffffU);
    for(auto &v:wave)v.store(0);

    workerDone.store(0);
    if(xTaskCreate(entry,"pgSpeaker",TASK_STACK,this,2,&task)!=pdPASS){
      workerDone.store(1);task=nullptr;freePages();return false;
    }
    return true;
  }
  bool append(const uint8_t *p,size_t n){
    if(!task||inputDone.load()||(n&1)||(!p&&n))return false;
    while(n&&!bad()){
      uint32_t pos=produced.load();
      if(!partial){
        uint32_t t=millis();
        while(pos-consumed.load()>=capacity&&!bad()){
          if(millis()-t>=5000)return false;
          vTaskDelay(1);
        }
        if(bad())return false;
      }
      uint8_t *frame=slot(pos);
      while(n&&partial<SAMPLES){
        int16_t sample=(int16_t)(p[0]|(uint16_t(p[1])<<8));
        uint8_t code=encoder.encode(sample);
        if(partial&1)frame[2+partial/2]|=code<<4;
        else frame[2+partial/2]=code;
        ++partial;p+=2;n-=2;
      }
      if(partial==SAMPLES)publish();
    }
    return !n&&!bad();
  }
  bool finishInput(){
    if(!task||bad()||inputDone.load())return false;
    if(partial)publish();
    inputDone.store(1);return true;
  }
  void cancel(){aborted.store(1);}
  uint32_t capacityMs()const{return capacity*20;}
  uint32_t startMs()const{return startFrames*20;}
  uint32_t maxGapMs()const{return maxWriteGap.load();}
  bool finished() const{return workerDone.load()!=0;}
  bool failed() const{return error.load()!=0;}
  bool started() const{return hasFirst.load()!=0;}
  uint32_t firstWrite() const{return firstAt.load();}
  uint32_t bytesPlayed() const{return played.load();}
  uint32_t rebufferCount() const{return rebuffer.load();}
  uint32_t peakBacklog() const{return maxAhead.load();}
  uint32_t stackWatermark() const{return minStack.load();}
  void waveform(int16_t out[32]) const{
    for(size_t i=0;i<32;i++){uint32_t a=wave[i].load();out[i]=(int16_t)(a>32767?32767:a);}
  }

  bool release(){
    if(!finished())return false;
    task=nullptr;freePages();return true;
  }
};
}
