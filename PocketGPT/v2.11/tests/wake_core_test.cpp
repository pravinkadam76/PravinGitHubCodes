#include "../PocketGPT/wake_core.h"
#include <cassert>
#include <iostream>
using namespace WakeCore;
// Synthetic frequency sequences test the math and state machine, not speech accuracy.
static void block(int16_t *p,unsigned frame,unsigned pattern,float shift=1.0f,int gain=4000){
  const float seq[2][6]={{190,320,560,920,460,710},{1100,1800,400,230,1550,2400}};
  float f=seq[pattern][(frame/6)%6]*shift;
  for(unsigned i=0;i<BLOCK;i++){
    float t=i/16000.f;p[i]=(int16_t)(gain*(0.7f*sinf(2*kWakePi*f*t)+0.15f*sinf(2*kWakePi*f*2*t)));
  }
}
static Phrase make(Extractor &x,unsigned pattern,float shift,int gain){
  Phrase p={};p.length=36;int16_t data[BLOCK];
  for(unsigned i=0;i<p.length;i++){block(data,i,pattern,shift,gain);p.frames[i]=x.extract(data);}
  return p;
}
int main(){
  // Partial and zero-length DMA reads: verify byte assembly, timeout and odd-length rejection.
  uint8_t output[BLOCK*2]={};uint32_t now=0;size_t sent=0;unsigned calls=0;
  bool assembled=readExactBlock(output,[&](uint8_t *dst,size_t want,size_t &got){
    ++calls;now+=7;got=want<126?want:126;
    for(size_t i=0;i<got;i++)dst[i]=(uint8_t)((sent+i)&255);
    sent+=got;return true;
  },[&](){return now;},[&](){++now;});
  assert(assembled&&calls>1&&sent==sizeof(output));
  for(size_t i=0;i<sizeof(output);i++)assert(output[i]==(uint8_t)i);
  now=0;assert(!readExactBlock(output,[&](uint8_t*,size_t,size_t &got){got=0;now+=55;return true;},[&](){return now;},[&](){++now;}));
  now=0;assert(!readExactBlock(output,[&](uint8_t*,size_t,size_t &got){got=3;return true;},[&](){return now;},[&](){++now;}));
  static Extractor ex;
  Model m=emptyModel();assert(valid(m)&&m.enabled==0);
  m.count=3;m.samples[0]=make(ex,0,1.0f,4000);m.samples[1]=make(ex,0,1.005f,3500);m.samples[2]=make(ex,0,0.995f,4700);
  m.checksum=checksum(m);assert(valid(m)&&consistent(m));
  assert(distance(m.samples[0],m.samples[0])==0);
  float score=0;
  Phrase close=make(ex,0,1.002f,4100),different=make(ex,1,1.f,4000);
  assert(match(m,close,score));
  assert(!match(m,different,score));
  for(unsigned sensitivity=0;sensitivity<=2;sensitivity++){
    m.sensitivity=sensitivity;
    auto good=classify(m,close,calibration(m));
    auto bad=classify(m,different,calibration(m));
    std::cout<<"Sensitivity "<<sensitivity<<": close="<<good.score<<" unrelated="<<bad.score<<" threshold="<<good.threshold<<"\n";
    assert(good.matched&&!bad.matched);
  }
  m.sensitivity=1;
  m.samples[1]=different;assert(!consistent(m));
  m.checksum=checksum(m);assert(valid(m));
  m.samples[1].frames[0].c[0]^=1;assert(!valid(m)); // tamper/corruption
  Segmenter seg;int16_t pcm[BLOCK]={};
  for(unsigned i=0;i<WARMUP;i++)assert(seg.feed(pcm,ex)==Result::None);
  assert(!seg.calibrating()&&seg.noiseFloor()==0);
  for(unsigned i=0;i<36;i++){block(pcm,i,0);assert(seg.feed(pcm,ex)==Result::None);}
  memset(pcm,0,sizeof(pcm));
  for(unsigned i=0;i<END_SILENCE-1;i++)assert(seg.feed(pcm,ex)==Result::None);
  assert(seg.feed(pcm,ex)==Result::PhraseReady&&seg.phrase.length==36);
  seg.reset();for(unsigned i=0;i<3;i++){block(pcm,i,0);seg.feed(pcm,ex);}
  assert(seg.finish()==Result::Rejected);
  seg.reset();
  bool overlong=false;
  for(unsigned i=0;i<MAX_FRAMES+12;i++){block(pcm,i,0);if(seg.feed(pcm,ex)==Result::Rejected){overlong=true;break;}}
  assert(overlong&&seg.rejection()==Reject::TooLong&&seg.calibrating());
  // Warm-up is intentionally quieter than speech; an elevated stationary
  // background should be calibrated rather than treated as a long phrase.
  seg.reset(true);
  for(unsigned i=0;i<WARMUP+15;i++){
    block(pcm,i,0,1.f,750);
    assert(seg.feed(pcm,ex)==Result::None);
  }
  assert(!seg.collecting()&&!seg.calibrating()&&seg.noiseFloor()>150);
  for(unsigned i=0;i<36;i++){block(pcm,i,0,1.f,4500);assert(seg.feed(pcm,ex)==Result::None);}
  for(unsigned i=0;i<END_SILENCE-1;i++){block(pcm,i,0,1.f,750);assert(seg.feed(pcm,ex)==Result::None);}
  block(pcm,0,0,1.f,750);assert(seg.feed(pcm,ex)==Result::PhraseReady&&seg.phrase.length==36);
  // An utterance almost the full stored duration is still accepted after
  // quiet tail extends beyond the array's capacity.
  seg.reset(true);memset(pcm,0,sizeof(pcm));
  for(unsigned i=0;i<WARMUP;i++)seg.feed(pcm,ex);
  for(unsigned i=0;i<MAX_FRAMES;i++){block(pcm,i,0);assert(seg.feed(pcm,ex)==Result::None);}
  memset(pcm,0,sizeof(pcm));for(unsigned i=0;i<END_SILENCE-1;i++)assert(seg.feed(pcm,ex)==Result::None);
  assert(seg.feed(pcm,ex)==Result::PhraseReady&&seg.phrase.length==MAX_FRAMES);
  std::cout<<"Wake FFT features, DTW accept/reject, corrupt model, adaptive noise, silence-tail boundary, short/overlong recovery passed (synthetic audio only).\n";
}
