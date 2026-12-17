#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Single versioned record; fixed layout and one NVS blob commit.
struct Credentials {
  uint32_t version;
  char ssid[33];
  char password[64];
  char apiKey[513];
};
constexpr uint32_t CREDENTIAL_VERSION=1;
inline bool validSSID(const char *s,size_t n) {
  if(!n || n>32 || strlen(s)!=n)return false;
  for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32 || (unsigned char)s[i]==127)return false;
  return true;
}
inline bool validPassword(const char *s,size_t n) {
  if(strlen(s)!=n || (n && (n<8 || n>63)))return false;
  for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32 || (unsigned char)s[i]>126)return false;
  return true;
}
inline bool validAPIKey(const char *s,size_t n) {
  if(n<20 || n>512 || strlen(s)!=n || strncmp(s,"sk-",3))return false;
  for(size_t i=0;i<n;i++)if((unsigned char)s[i]<33 || (unsigned char)s[i]>126)return false;
  return true;
}
inline bool validCredentials(const Credentials &c) {
  if(c.version!=CREDENTIAL_VERSION || !memchr(c.ssid,0,sizeof(c.ssid)) ||
     !memchr(c.password,0,sizeof(c.password)) || !memchr(c.apiKey,0,sizeof(c.apiKey)))return false;
  return validSSID(c.ssid,strlen(c.ssid)) && validPassword(c.password,strlen(c.password)) && validAPIKey(c.apiKey,strlen(c.apiKey));
}
