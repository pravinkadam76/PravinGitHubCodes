#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <math.h>
// Standalone 128x64 SH1106 driver, using only core Wire. Optional hardware.
// Default Grove signal pins: G26 SDA, G32 SCL. Use 3.3V pull-ups.
namespace OLED {
constexpr uint8_t SDA_PIN=26,SCL_PIN=32;
enum class Mode:uint8_t{Boot,Setup,Offline,Idle,WakeIdle,Enroll,Listening,Thinking,Speaking,Muted,Error};
static bool found=false;
static uint8_t address=0x3c;
static uint8_t buffer[1024],heights[32];
static unsigned pageNext=8;
static uint32_t renderAt=0;
static Mode current=Mode::Boot;
static char detail[23]={};
static const uint8_t letters[36][5]={
{0x7e,0x09,0x09,0x09,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},
{0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},{0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},
{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
{0x7f,2,0x0c,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},{0x7f,9,9,9,6},
{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7f,1,1},
{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},
{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
{0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},
{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x30},{1,0x71,9,5,3},
{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1e}};
static bool tx(uint8_t control,const uint8_t *p,size_t n){
  Wire.beginTransmission(address);Wire.write(control);Wire.write(p,n);
  return Wire.endTransmission()==0;
}
static bool probe(uint8_t a){Wire.beginTransmission(a);return Wire.endTransmission()==0;}
static void begin(){
  Wire.begin(SDA_PIN,SCL_PIN,400000);Wire.setTimeOut(12);
  if(probe(0x3c))address=0x3c;else if(probe(0x3d))address=0x3d;else{Serial.println("[OLED] No display found; voice remains available");return;}
  // SH1106 DC-DC, remap and 64-line multiplex. Not SSD1306 horizontal mode.
  const uint8_t init[]={0xae,0xd5,0x80,0xa8,0x3f,0xd3,0x00,0x40,0xad,0x8b,0xa1,0xc8,0xda,0x12,0x81,0x8f,0xd9,0x22,0xdb,0x35,0xa4,0xa6,0xaf};
  found=tx(0,init,sizeof(init));
  Serial.printf("[OLED] SH1106 %s at 0x%02X SDA=26 SCL=32\n",found?"initialized":"failed",address);
}
static void dot(int x,int y){
  if(x>=0&&x<128&&y>=0&&y<64)buffer[(y/8)*128+x]|=(uint8_t)(1<<(y%8));
}
static void line(int x,int y,int x1,int y1){
  int dx=abs(x1-x),sx=x<x1?1:-1,dy=-abs(y1-y),sy=y<y1?1:-1,e=dx+dy;
  for(;;){dot(x,y);if(x==x1&&y==y1)break;int t=2*e;if(t>=dy){e+=dy;x+=sx;}if(t<=dx){e+=dx;y+=sy;}}
}
static void text(int x,int y,const char *s){
  for(;*s&&x<124;s++,x+=6){
    char c=*s;if(c>='a'&&c<='z')c-=32;
    int index=(c>='A'&&c<='Z')?c-'A':(c>='0'&&c<='9')?26+c-'0':-1;
    for(int k=0;k<5;k++){
      uint8_t col=index>=0?letters[index][k]:0;
      if(c=='.'&&k==2)col=0x40;
      if(c==':'&&k==2)col=0x24;
      if(c=='-'&&k>0&&k<4)col=0x08;
      if(c=='/'&&k<5)col=(uint8_t)(1<<(5-k));
      for(int bit=0;bit<7;bit++)if(col&(1<<bit))dot(x+k,y+bit);
    }
  }
}
static void centered(int y,const char *s){int x=(128-(int)strlen(s)*6)/2;text(x<0?0:x,y,s);}
static const char *label(){
  switch(current){
    case Mode::Boot:return "STARTING";case Mode::Setup:return "SETUP WIFI";
    case Mode::Offline:return "CONNECTING";case Mode::Idle:return "HOLD TO SPEAK";
    case Mode::WakeIdle:return "HEY POCKETGPT";case Mode::Enroll:return "ENROLL WAKE WORD";
    case Mode::Listening:return "LISTENING";case Mode::Thinking:return "THINKING";
    case Mode::Muted:return "MIC MUTED";
    case Mode::Speaking:return "SPEAKING";default:return "CHECK DEVICE";
  }
}
static void draw(){
  memset(buffer,0,sizeof(buffer));centered(1,"POCKETGPT");line(1,10,126,10);
  const bool live=current==Mode::Listening||current==Mode::Speaking;
  if(live){
    // Actual per-bin PCM magnitude: not an unrelated fake animation.
    for(unsigned i=0;i<32;i++){
      int x=2+(int)i*4,amp=heights[i];if(amp<1)amp=1;
      line(x,30-amp,x,30+amp);line(x+1,30-amp,x+1,30+amp);
    }
  }else if(current==Mode::Muted){
    line(60,18,68,18);line(60,18,60,28);line(68,18,68,28);
    line(60,28,62,30);line(62,30,66,30);line(66,30,68,28);
    line(55,26,55,30);line(55,30,60,35);line(60,35,68,35);
    line(68,35,73,30);line(73,30,73,26);
    line(64,35,64,40);line(59,40,69,40);
    line(51,16,76,41);line(52,16,77,41);
  }else if(current==Mode::Thinking){
    int phase=(millis()/180)%7;
    for(int i=0;i<7;i++){int x=40+i*8,h=i==phase?7:2;line(x,30-h,x,30+h);line(x+1,30-h,x+1,30+h);}
  }else{
    // Quiet centered standby pulse, distinct from PCM waveform.
    const int pts[9]={0,1,3,6,10,6,3,1,0};
    for(int i=0;i<9;i++){int x=44+i*5;int a=pts[i];line(x,30-a,x,30+a);}
  }
  centered(47,label());if(detail[0])centered(56,detail);
}
static void tick(){
  if(!found)return;
  if(pageNext>=8){
    if(millis()-renderAt<115)return;
    draw();pageNext=0;renderAt=millis();
  }
  // Two pages per call: avoids a long blocking 1KB I2C transfer in audio loops.
  for(unsigned n=0;n<2&&pageNext<8;n++,pageNext++){
    // SH1106 132-wide controller; common 128-wide modules start at column 2.
    uint8_t cmd[]={uint8_t(0xb0|pageNext),0x02,0x10};
    if(!tx(0,cmd,sizeof(cmd))){found=false;return;}
    for(unsigned off=0;off<128;off+=16)if(!tx(0x40,buffer+pageNext*128+off,16)){found=false;return;}
  }
}
static void set(Mode next,const char *d=""){
  if(current==next&&!strcmp(detail,d))return;
  current=next;snprintf(detail,sizeof(detail),"%.21s",d);memset(heights,0,sizeof(heights));
  if(found){draw();pageNext=0;renderAt=millis();tick();}
}
static void immediate(Mode next,const char *d=""){
  set(next,d);while(found&&pageNext<8)tick();
}
static void samples(const int16_t *pcm,size_t count,size_t stride=1){
  if(!found||!count)return;
  for(unsigned i=0;i<32;i++){
    size_t a=i*count/32,b=(i+1)*count/32;int32_t peak=0;
    for(size_t j=a;j<b;j++){int32_t v=pcm[j*stride];if(v<0)v=-v;if(v>peak)peak=v;}
    int height=(int)(16.f*sqrtf(peak/32768.f)+0.5f);if(height>16)height=16;
    heights[i]=(uint8_t)((height+(int)heights[i])/2);
  }
  tick();
}
}
