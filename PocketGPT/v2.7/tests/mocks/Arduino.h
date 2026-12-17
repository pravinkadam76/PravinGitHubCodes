#pragma once
// Host-only Arduino subset; not included in the ESP32 sketch.
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <type_traits>
#define F(x) x
class String{
  std::string value;
public:
  String()=default;
  String(const char *s):value(s?s:""){}
  String(const std::string &s):value(s){}
  template<class T,typename std::enable_if<std::is_integral<T>::value,int>::type=0>
  String(T n):value(std::to_string((long long)n)){}
  const char *c_str()const{return value.c_str();}
  size_t length()const{return value.size();}
  bool reserve(size_t n){value.reserve(n);return true;}
  String &operator+=(const String &s){value+=s.value;return *this;}
  String &operator+=(const char *s){value+=s;return *this;}
  String &operator+=(char c){value+=c;return *this;}
  friend String operator+(String a,const String &b){a+=b;return a;}
  bool operator==(const String &s)const{return value==s.value;}
  bool operator!=(const String &s)const{return !(*this==s);}
  int indexOf(char c)const{auto i=value.find(c);return i==std::string::npos?-1:(int)i;}
};
struct SerialMock{
  void println(const char*){}
  template<typename... A>void printf(const char*,A...){}
};
static SerialMock Serial;
struct ESPMock{uint64_t getEfuseMac(){return 0x1234;}unsigned getFreeHeap(){return 220*1024;}void restart(){++restarts;}unsigned restarts=0;};
static ESPMock ESP;
static uint32_t fakeClock=0;
inline uint32_t millis(){return fakeClock;}
inline void delay(uint32_t ms){fakeClock+=ms;}
