#include "../PocketGPT/wake_core.h"
#include <cassert>
#include <iostream>
using namespace WakeCore;
// Synthetic frequency sequences test the math and state machine, not speech accuracy.
static void block(int16_t *p,unsigned frame,unsigned pattern,float shift=1.0f,int gain=4000){
  const float seq[2][6]={{190,320,560,920,460,710},{1100,1800,400,230,1550,2400}};
  float f=seq[pattern][(frame/6)%6]*shift;
  for(unsigned i=0;i<BLOCK;i++){
    float t=i/16000.f;p[i]=(int16_t)(gain*(0.7f*sinf(2*PI*f*t)+0.15f*sinf(2*PI*f*2*t)));
  }
}
static Phrase make(Extractor &x,unsigned pattern,float shift,int gain){
  Phrase p={};p.length=36;int16_t data[BLOCK];
  for(unsigned i=0;i<p.length;i++){block(data,i,pattern,shift,gain);p.frames[i]=x.extract(data);}
  return p;
}
int main(){
  static Extractor ex;
  Model m=emptyModel();assert(valid(m)&&m.enabled==0);
  m.count=3;m.samples[0]=make(ex,0,1.0f,4000);m.samples[1]=make(ex,0,1.005f,3500);m.samples[2]=make(ex,0,0.995f,4700);
  m.checksum=checksum(m);assert(valid(m)&&consistent(m));
  assert(distance(m.samples[0],m.samples[0])==0);
  float score=0;
  Phrase close=make(ex,0,1.002f,4100),different=make(ex,1,1.f,4000);
  assert(match(m,close,score));
  assert(!match(m,different,score));
  m.samples[1]=different;assert(!consistent(m));
  m.checksum=checksum(m);assert(valid(m));
  m.samples[1].frames[0].c[0]^=1;assert(!valid(m)); // tamper/corruption
  Segmenter seg;int16_t pcm[BLOCK]={};
  for(unsigned i=0;i<10;i++)assert(seg.feed(pcm,ex)==Result::None);
  for(unsigned i=0;i<36;i++){block(pcm,i,0);assert(seg.feed(pcm,ex)==Result::None);}
  memset(pcm,0,sizeof(pcm));
  for(unsigned i=0;i<END_SILENCE-1;i++)assert(seg.feed(pcm,ex)==Result::None);
  assert(seg.feed(pcm,ex)==Result::PhraseReady&&seg.phrase.length==36);
  seg.reset();for(unsigned i=0;i<3;i++){block(pcm,i,0);seg.feed(pcm,ex);}
  assert(seg.finish()==Result::Rejected);
  seg.reset();
  for(unsigned i=0;i<MAX_FRAMES+12;i++){block(pcm,i,0);seg.feed(pcm,ex);}
  memset(pcm,0,sizeof(pcm));for(unsigned i=0;i<END_SILENCE-1;i++)seg.feed(pcm,ex);
  assert(seg.feed(pcm,ex)==Result::Rejected);
  std::cout<<"Wake FFT features, DTW accept/reject, corrupt model, silence segmentation, short/overlong rejection passed (synthetic audio only).\n";
}
