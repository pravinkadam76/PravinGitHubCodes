#pragma once
#include "Arduino.h"
#include <map>
#include <vector>
class Preferences{
public:
  static std::map<std::string,std::vector<uint8_t>> blobs;
  static std::map<std::string,String> strings;
  static bool failWrite;
  bool begin(const char*,bool){return true;}
  void end(){}
  bool isKey(const char *k){return blobs.count(k)||strings.count(k);}
  size_t getBytesLength(const char *k){auto it=blobs.find(k);return it==blobs.end()?0:it->second.size();}
  size_t getBytes(const char *k,void *buffer,size_t len){auto it=blobs.find(k);if(it==blobs.end()||len<it->second.size())return 0;memcpy(buffer,it->second.data(),it->second.size());return it->second.size();}
  size_t putBytes(const char *k,const void *buffer,size_t len){if(failWrite)return 0;const auto *b=(const uint8_t*)buffer;blobs[k]=std::vector<uint8_t>(b,b+len);return len;}
  String getString(const char *k,const char *d){auto it=strings.find(k);return it==strings.end()?String(d):it->second;}
  size_t putString(const char *k,const String &v){if(failWrite)return 0;strings[k]=v;return v.length();}
};
