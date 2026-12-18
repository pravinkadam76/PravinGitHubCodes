#include "../PocketGPT/ima.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main(){
  RamAudio::Ima a,b;
  assert(a.decode(7)==11 && a.index==8);
  assert(a.decode(15)==-19 && a.index==16);
  a=RamAudio::Ima();
  double noise=0,power=0;
  for(int i=0;i<96000;i++){
    int16_t x=std::lround(13000*sin(i*0.081)+3200*sin(i*0.317));
    uint8_t code=a.encode(x);
    double y=b.decode(code);
    assert(a.predictor==y&&a.index==b.index);
    noise+=(x-y)*(x-y);power+=double(x)*x;
  }
  double snr=10*log10(power/noise);
  printf("Local ADPCM two-tone synthetic SNR %.2f dB\n",snr);
  assert(snr>30);
  for(int i=0;i<30000;i++){
    int16_t v=i%2?-32768:32767;
    uint8_t code=a.encode(v);assert(b.decode(code)==a.predictor);
    assert(b.index<=88&&b.index>=0);
  }
}
