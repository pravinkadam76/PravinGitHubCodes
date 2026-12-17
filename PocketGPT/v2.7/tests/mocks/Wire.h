#pragma once
#include "Arduino.h"
#include <vector>
struct WireMock {
  uint8_t addr=0,device=0x3c;bool dataFailure=false;
  int sda=-1,scl=-1;uint32_t hz=0;
  std::vector<uint8_t> bytes;
  std::vector<std::vector<uint8_t>> packets;
  bool begin(int a,int b,uint32_t c){sda=a;scl=b;hz=c;return true;}
  void setTimeOut(uint16_t){}
  void beginTransmission(uint8_t a){addr=a;bytes.clear();}
  size_t write(uint8_t b){bytes.push_back(b);return 1;}
  size_t write(const uint8_t *p,size_t n){bytes.insert(bytes.end(),p,p+n);return n;}
  uint8_t endTransmission(){packets.push_back(bytes);return addr==device&&!dataFailure?0:4;}
};
static WireMock Wire;
