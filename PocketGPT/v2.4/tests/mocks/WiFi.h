#pragma once
#include "Arduino.h"
class IPAddress{public:IPAddress(int,int,int,int){}};
enum{WIFI_OFF,WIFI_STA,WIFI_AP,WL_CONNECTED};
struct WiFiMock{
  int state=WIFI_OFF;
  void setAutoReconnect(bool){}
  void disconnect(bool,bool){}
  void mode(int s){state=s;}
  void setSleep(bool){}
  void begin(const char*,const char*){}
  int status(){return WL_CONNECTED;}
  bool softAPConfig(IPAddress,IPAddress,IPAddress){return true;}
  bool softAP(const char*,const char*,int,int,int){return true;}
  void softAPdisconnect(bool){}
};
static WiFiMock WiFi;
