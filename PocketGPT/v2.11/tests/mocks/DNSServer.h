#pragma once
#include "WiFi.h"
struct DNSServer{
  static bool active;
  bool start(int,const char*,IPAddress){active=true;return true;}
  void stop(){active=false;}
  void processNextRequest(){}
};
