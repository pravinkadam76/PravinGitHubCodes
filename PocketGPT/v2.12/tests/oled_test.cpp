#include "../PocketGPT/oled_sh1106.h"
#include <cassert>
#include <iostream>
int main(){
  using namespace OLED;
  Wire.device=0x3d;begin();assert(found&&address==0x3d&&Wire.sda==26&&Wire.scl==32);
  immediate(Mode::Speaking);
  assert(pageNext>=8);
  bool foundColumn=false;
  for(auto &p:Wire.packets)if(p.size()==4&&p[0]==0&&p[1]==0xb0&&p[2]==2&&p[3]==0x10)foundColumn=true;
  assert(foundColumn);
  int16_t pcm[256]={};
  for(unsigned n=0;n<256;n++)pcm[n]=(n%2?12000:-12000);
  for(int i=0;i<5;i++){delay(120);samples(pcm,256);}
  assert(heights[0]>6&&heights[0]==heights[31]);
  for(auto &v:pcm)v=0;
  for(int i=0;i<6;i++)samples(pcm,256);
  assert(heights[0]==0);
  immediate(Mode::Muted,"192.168.1.2");
  assert(!strcmp(label(),"MIC MUTED") && pageNext>=8);
  Wire.dataFailure=true;delay(120);tick();assert(!found);
  std::cout<<"SH1106 I2C address fallback, column offset, PCM-reactive envelope, mute and disconnected-display fallback passed (mock Wire).\n";
}
