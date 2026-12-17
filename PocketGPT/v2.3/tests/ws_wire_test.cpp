#include "../PocketGPT/ws_wire.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
  uint8_t h[14],mask[4]={0x37,0xfa,0x21,0x3d};
  assert(PocketWire::clientHeader(h,1,5,mask)==6);
  assert(h[0]==0x81 && h[1]==0x85 && !memcmp(h+2,mask,4));
  uint8_t masked[5];
  PocketWire::maskPayload(masked,(const uint8_t*)"Hello",5,0,mask);
  const uint8_t expected[5]={0x7f,0x9f,0x4d,0x51,0x58};
  assert(!memcmp(masked,expected,5));
  assert(PocketWire::clientHeader(h,1,126,mask)==8 && h[1]==0xfe && h[2]==0 && h[3]==126);
  assert(PocketWire::clientHeader(h,1,65535,mask)==8 && PocketWire::networkLength(h+2,2)==65535);
  assert(PocketWire::clientHeader(h,1,65536,mask)==14 && h[1]==0xff && PocketWire::networkLength(h+2,8)==65536);
  assert(PocketWire::validServerHeader(0x81,5));
  assert(!PocketWire::validServerHeader(0xc1,5));
  assert(!PocketWire::validServerHeader(0x81,0x85));
  uint8_t a[5];PocketWire::maskPayload(a,(const uint8_t*)"Hello",1,0,mask);
  PocketWire::maskPayload(a+1,(const uint8_t*)"ello",4,1,mask);
  assert(!memcmp(a,expected,5));
  puts("RFC6455 header, length and masking checks passed.");
}
