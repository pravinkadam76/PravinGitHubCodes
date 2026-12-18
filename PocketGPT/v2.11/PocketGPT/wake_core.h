#pragma once
// Compact speaker-dependent, offline keyword template matcher. No cloud ML,
// not a universal ASR/wake-word model. Input: unscaled 16-bit mono 16 kHz PCM.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
namespace WakeCore {
constexpr unsigned BLOCK=512, FFT=256, BANDS=16, DIM=12, MAX_FRAMES=78, MIN_FRAMES=17, TEMPLATES=3;
constexpr unsigned END_SILENCE=15; // ~480ms gap; tolerate natural internal pauses
constexpr unsigned WARMUP=14; // at 32ms/block, ~450ms of room-noise calibration
constexpr float kWakePi=3.14159265358979323846f;
struct Feature { int8_t c[DIM]; };
struct Phrase { uint8_t length; Feature frames[MAX_FRAMES]; };
struct Model {
  uint32_t magic;
  uint8_t enabled, sensitivity, count, reserved;
  Phrase samples[TEMPLATES];
  uint32_t checksum;
};
constexpr uint32_t MAGIC=0x574b3631;
inline uint32_t checksum(const Model &m){
  const uint8_t *p=(const uint8_t*)&m;uint32_t h=2166136261U;
  for(size_t n=0;n<offsetof(Model,checksum);n++){h^=p[n];h*=16777619U;}return h;
}
inline bool valid(const Model &m){
  if(m.magic!=MAGIC || m.enabled>1 || m.sensitivity>2 || m.reserved || (m.count!=0&&m.count!=TEMPLATES) || (m.enabled&&m.count!=TEMPLATES) || m.checksum!=checksum(m))return false;
  for(unsigned i=0;i<m.count;i++)if(m.samples[i].length<MIN_FRAMES||m.samples[i].length>MAX_FRAMES)return false;
  return true;
}
inline Model emptyModel(){
  Model m={};m.magic=MAGIC;m.sensitivity=1;m.checksum=checksum(m);return m;
}
inline unsigned energy(const int16_t *p,size_t n){
  if(!n)return 0;
  int64_t total=0;for(size_t i=0;i<n;i++)total+=p[i];
  int32_t dc=(int32_t)(total/(int64_t)n);uint32_t sum=0;
  for(size_t i=0;i<n;i++){int32_t v=(int32_t)p[i]-dc;sum+=(uint32_t)(v<0?-v:v);}
  return sum/n;
}
// Portable I2S block assembly; driver may return several short reads.
// Each callback receives a bounded byte count and reports the bytes received.
template<class Reader,class Clock,class Pause>
inline bool readExactBlock(uint8_t *dst,Reader reader,Clock clock,Pause pause){
  const size_t size=BLOCK*sizeof(int16_t);
  size_t used=0;uint32_t started=clock();
  while(used<size&&(uint32_t)(clock()-started)<160){
    size_t got=0;
    if(!reader(dst+used,size-used,got)||got>size-used||(got&1))return false;
    used+=got;
    if(!got)pause();
  }
  return used==size;
}
class Extractor {
  float re[FFT],im[FFT],window[FFT],cosine[DIM][BANDS];
  uint8_t edges[BANDS+2];
  bool initialized=false;
  void init(){
    for(unsigned i=0;i<FFT;i++)window[i]=0.5f-0.5f*cosf(2*kWakePi*i/(FFT-1));
    float lo=2595*log10f(1+100.f/700), hi=2595*log10f(1+3800.f/700);
    for(unsigned i=0;i<BANDS+2;i++){
      float hz=700*(powf(10,(lo+(hi-lo)*i/(BANDS+1))/2595)-1);
      edges[i]=(uint8_t)(hz*FFT/8000.f+0.5f);
    }
    for(unsigned d=0;d<DIM;d++)for(unsigned k=0;k<BANDS;k++)cosine[d][k]=cosf(kWakePi*(d+1)*(k+0.5f)/BANDS);
    initialized=true;
  }
public:
  Feature extract(const int16_t *p){
    if(!initialized)init();
    float sum=0;
    for(unsigned i=0;i<FFT;i++){re[i]=(p[2*i]+p[2*i+1])*0.5f;sum+=re[i];}
    float dc=sum/FFT;
    for(unsigned i=0;i<FFT;i++){re[i]=(re[i]-dc)*window[i]/32768.f;im[i]=0;}
    for(unsigned i=1,j=0;i<FFT;i++){
      unsigned bit=FFT>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;
      if(i<j){float t=re[i];re[i]=re[j];re[j]=t;}
    }
    for(unsigned size=2;size<=FFT;size*=2){
      float angle=-2*kWakePi/size,wr=cosf(angle),wi=sinf(angle);
      for(unsigned base=0;base<FFT;base+=size){
        float r=1,i=0;
        for(unsigned j=0;j<size/2;j++){
          unsigned a=base+j,b=a+size/2;
          float tr=r*re[b]-i*im[b],ti=r*im[b]+i*re[b];
          re[b]=re[a]-tr;im[b]=im[a]-ti;re[a]+=tr;im[a]+=ti;
          float next=r*wr-i*wi;i=r*wi+i*wr;r=next;
        }
      }
    }
    float logs[BANDS];
    for(unsigned b=0;b<BANDS;b++){
      unsigned a=edges[b],c=edges[b+1],z=edges[b+2];float power=0;
      for(unsigned k=a;k<=z&&k<FFT/2;k++){
        float w=k<c?(float)(k-a)/(c>a?c-a:1):(float)(z-k)/(z>c?z-c:1);
        if(k==c)w=1;
        power+=w*(re[k]*re[k]+im[k]*im[k]);
      }
      logs[b]=logf(power+1e-7f);
    }
    Feature out={};
    for(unsigned d=0;d<DIM;d++){
      float v=0;for(unsigned k=0;k<BANDS;k++)v+=logs[k]*cosine[d][k];
      int q=(int)lroundf(v*2.2f);if(q>127)q=127;if(q< -127)q=-127;out.c[d]=(int8_t)q;
    }
    return out;
  }
};
enum class Result:uint8_t{None,PhraseReady,Rejected};
enum class Reject:uint8_t{None,TooShort,TooLong};
inline unsigned startGate(unsigned noise){
  unsigned g=noise*2+50;if(g<95)g=95;return g>3500?3500:g;
}
inline unsigned endGate(unsigned noise){
  unsigned g=noise*3/2+32;if(g<65)g=65;return g>3000?3000:g;
}
class Segmenter {
  unsigned noise=65,quiet=0,seen=0,lastVoice=0,warm=WARMUP,warmMin=65535;
  bool speaking=false;
  Reject reason=Reject::None;
public:
  Phrase phrase={};
  unsigned frames()const{return phrase.length;}
  unsigned noiseFloor()const{return noise;}
  unsigned gate()const{return speaking?endGate(noise):startGate(noise);}
  bool collecting()const{return speaking;}
  bool calibrating()const{return warm!=0;}
  Reject rejection()const{return reason;}
  void reset(bool resetNoise=false){
    phrase.length=0;quiet=0;seen=0;lastVoice=0;speaking=false;reason=Reject::None;
    if(resetNoise){noise=65;warm=WARMUP;warmMin=65535;}
  }
  // Both enrollment and live detection consume identical 32ms frames.
  // Measure ambient before speech rather than assuming a fixed quiet-room level.
  Result feed(const int16_t *p,Extractor &ex){
    unsigned e=energy(p,BLOCK);
    if(warm){
      if(e<warmMin)warmMin=e;
      if(--warm==0){noise=warmMin;warmMin=65535;}
      return Result::None;
    }
    bool voiced=e>gate();
    if(!speaking){
      if(!voiced){
        // Faster downward tracking prevents a loud preceding sound suppressing speech.
        noise=(noise*(e<noise?7:31)+e)/(e<noise?8:32);
        return Result::None;
      }
      speaking=true;phrase.length=0;quiet=0;seen=0;lastVoice=0;reason=Reject::None;
    }
    ++seen;
    if(voiced){quiet=0;lastVoice=seen;}else ++quiet;
    // Only voiced overflow is a too-long phrase. Trailing silence may continue
    // past the stored feature array without invalidating a correctly sized phrase.
    if(lastVoice>MAX_FRAMES){
      reset(true);reason=Reject::TooLong;return Result::Rejected;
    }
    if(seen<=MAX_FRAMES)phrase.frames[phrase.length++]=ex.extract(p);
    if(quiet<END_SILENCE)return Result::None;
    return finish();
  }
  Result finish(){
    if(!speaking)return Result::None;
    speaking=false;phrase.length=(uint8_t)(lastVoice>MAX_FRAMES?MAX_FRAMES:lastVoice);
    quiet=0;seen=0;lastVoice=0;
    if(phrase.length<MIN_FRAMES){reason=Reject::TooShort;return Result::Rejected;}
    return Result::PhraseReady;
  }
};
inline float distance(const Phrase &a,const Phrase &b){
  unsigned n=a.length,m=b.length;
  if(n<MIN_FRAMES||m<MIN_FRAMES||n>MAX_FRAMES||m>MAX_FRAMES||n*2<m||m*2<n)return 1e6f;
  // Banded dynamic time warping, bounded memory. Penalize insertions/deletions.
  float prev[MAX_FRAMES+1],cur[MAX_FRAMES+1];const float INF=1e6f;
  constexpr unsigned EDGE=3;
  for(unsigned j=0;j<=m;j++)prev[j]=j<=EDGE?j*3.f:INF;
  float bestEnd=INF;
  for(unsigned i=1;i<=n;i++){
    cur[0]=i<=EDGE?i*3.f:INF;
    int center=(int)((i*m+n/2)/n);
    for(unsigned j=1;j<=m;j++){
      if((int)j<center-12||(int)j>center+12){cur[j]=INF;continue;}
      unsigned diff=0;for(unsigned d=0;d<DIM;d++){int x=a.frames[i-1].c[d]-b.frames[j-1].c[d];diff+=(unsigned)(x<0?-x:x);}
      float cost=diff/(float)DIM;
      float best=fminf(prev[j-1],fminf(prev[j]+3.f,cur[j-1]+3.f));
      cur[j]=cost+best;
    }
    if(n-i<=EDGE)bestEnd=fminf(bestEnd,cur[m]+(n-i)*3.f);
    memcpy(prev,cur,(m+1)*sizeof(float));
  }
  for(unsigned j=0;j<=EDGE&&j<m;j++)bestEnd=fminf(bestEnd,prev[m-j]+j*3.f);
  return bestEnd*2/(n+m);
}
inline float median3(float a,float b,float c){return a+b+c-fminf(a,fminf(b,c))-fmaxf(a,fmaxf(b,c));}
inline float calibration(const Model &m){return median3(distance(m.samples[0],m.samples[1]),distance(m.samples[0],m.samples[2]),distance(m.samples[1],m.samples[2]));}
inline bool consistent(const Model &m){
  if(m.count!=TEMPLATES)return false;
  float a=distance(m.samples[0],m.samples[1]),b=distance(m.samples[0],m.samples[2]),c=distance(m.samples[1],m.samples[2]);
  return fmaxf(a,fmaxf(b,c))<=23.f && median3(a,b,c)<=16.f;
}
// Score is a distance in feature units, NOT a probability. Expose it alongside
// the threshold and the three individual distances instead of silently failing.
struct MatchInfo { float score,threshold,individual[TEMPLATES];bool matched; };
inline float limit(const Model &m,float cal){
  if(m.sensitivity==0)return fminf(18.f,fmaxf(9.f,cal*1.15f+3.f));
  if(m.sensitivity==2)return fminf(26.f,fmaxf(15.f,cal*1.55f+6.f));
  return fminf(22.f,fmaxf(12.f,cal*1.35f+4.f));
}
inline MatchInfo classify(const Model &m,const Phrase &p,float cal){
  MatchInfo result={1e6f,0,{1e6f,1e6f,1e6f},false};
  if(m.count!=TEMPLATES)return result;
  result.threshold=limit(m,cal);
  for(unsigned i=0;i<TEMPLATES;i++)result.individual[i]=distance(p,m.samples[i]);
  result.score=median3(result.individual[0],result.individual[1],result.individual[2]);
  result.matched=result.score<=result.threshold; // two or more examples must agree
  return result;
}
inline bool match(const Model &m,const Phrase &p,float &score){
  MatchInfo result=classify(m,p,calibration(m));score=result.score;return result.matched;
}
}
