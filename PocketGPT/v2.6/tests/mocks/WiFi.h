#pragma once
#include "Arduino.h"
class IPAddress{
  uint8_t ip[4]={};
public:
  IPAddress()=default;
  IPAddress(int a,int b,int c,int d):ip{(uint8_t)a,(uint8_t)b,(uint8_t)c,(uint8_t)d}{}
  uint8_t operator[](size_t i)const{return ip[i];}
  bool operator==(const IPAddress &other)const{return memcmp(ip,other.ip,4)==0;}
  bool operator!=(const IPAddress &other)const{return !(*this==other);}
  String toString()const{char s[16];snprintf(s,sizeof(s),"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);return s;}
};
enum{WIFI_OFF,WIFI_STA,WIFI_AP,WL_CONNECTED};
struct WiFiMock{
  int state=WIFI_OFF;
  bool connected=true;
  IPAddress ip{192,168,1,42};
  IPAddress mask{255,255,255,0};
  int getMode(){return state;}
  IPAddress localIP(){return ip;}
  IPAddress subnetMask(){return mask;}
  int RSSI(){return -55;}
  void setAutoReconnect(bool){}
  void disconnect(bool,bool){}
  void mode(int s){state=s;}
  void setSleep(bool){}
  void begin(const char*,const char*){}
  int status(){return connected?WL_CONNECTED:0;}
  bool softAPConfig(IPAddress,IPAddress,IPAddress){return true;}
  bool softAP(const char*,const char*,int,int,int){return true;}
  void softAPdisconnect(bool){}
};
static WiFiMock WiFi;
