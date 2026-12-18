#pragma once
struct MDNSMock{
  bool active=false,service=false;
  bool begin(const char*){active=true;return true;}
  void addService(const char*,const char*,int){service=true;}
  void end(){active=false;service=false;}
};
static MDNSMock MDNS;
