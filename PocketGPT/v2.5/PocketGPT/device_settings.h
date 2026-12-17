#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "credential_rules.h"

constexpr uint32_t PROFILE_VERSION=2;
constexpr uint32_t PREFS_VERSION=1;
constexpr size_t NAME_CAP=33;
constexpr size_t VOICE_CAP=9;
constexpr const char *VOICE_CHOICES[]={"alloy","ash","ballad","coral","echo","sage","shimmer","verse","marin","cedar"};
constexpr size_t VOICE_COUNT=sizeof(VOICE_CHOICES)/sizeof(VOICE_CHOICES[0]);
// Keep index 0 as the original model; never silently spend on a different model.
constexpr const char *MODEL_CHOICES[]={"gpt-realtime-2.1-mini","gpt-realtime-1.5","gpt-realtime-2.1","gpt-realtime-mini"};
constexpr size_t MODEL_COUNT=sizeof(MODEL_CHOICES)/sizeof(MODEL_CHOICES[0]);

struct VoiceSettings{
  uint32_t version;
  uint8_t volume;         // digital gain: 0 to 100
  uint8_t micGain;        // 1x to 4x
  uint8_t responseLength; // 0 short, 1 balanced, 2 detailed
  uint8_t modelChoice;    // v2.4 reserved byte was always zero
  char assistantName[NAME_CAP];
  char voice[VOICE_CAP];
};
struct DeviceProfile{
  uint32_t version;
  Credentials credentials;
  VoiceSettings preferences;
};
inline VoiceSettings defaultVoiceSettings(){
  VoiceSettings s={};
  s.version=PREFS_VERSION;s.volume=75;s.micGain=2;s.responseLength=1;
  strcpy(s.assistantName,"PocketGPT");strcpy(s.voice,"marin");return s;
}
inline bool isSupportedVoice(const char *s){
  for(size_t i=0;i<VOICE_COUNT;i++)if(!strcmp(s,VOICE_CHOICES[i]))return true;
  return false;
}
inline bool validName(const char *s,size_t n){
  if(!n || n>=NAME_CAP || strlen(s)!=n || s[0]==' ' || s[n-1]==' ')return false;
  for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32 || (unsigned char)s[i]==127)return false;
  return true;
}
inline bool parseBoundedUInt(const char *s,size_t n,unsigned lo,unsigned hi,unsigned &out){
  if(!n || n>3 || strlen(s)!=n)return false;
  unsigned v=0;
  for(size_t i=0;i<n;i++){if(s[i]<'0'||s[i]>'9')return false;v=v*10+(unsigned)(s[i]-'0');}
  if(v<lo||v>hi)return false;
  out=v;return true;
}
inline bool validVoiceSettings(const VoiceSettings &p){
  return p.version==PREFS_VERSION && p.volume<=100 && p.micGain>=1 && p.micGain<=4 &&
         p.responseLength<=2 && p.modelChoice<MODEL_COUNT &&
         memchr(p.assistantName,0,sizeof(p.assistantName)) && memchr(p.voice,0,sizeof(p.voice)) &&
         validName(p.assistantName,strlen(p.assistantName)) && isSupportedVoice(p.voice);
}
inline const char *selectedModel(const VoiceSettings &p){
  return MODEL_CHOICES[p.modelChoice<MODEL_COUNT?p.modelChoice:0];
}
inline bool validProfile(const DeviceProfile &p){
  return p.version==PROFILE_VERSION && validCredentials(p.credentials) && validVoiceSettings(p.preferences);
}
inline uint32_t responseSeconds(uint8_t preset){
  return preset==0?12U:(preset==2?24U:18U);
}
inline unsigned responseTokens(uint8_t preset){
  return preset==0?250U:(preset==2?600U:400U);
}
inline unsigned responseWords(uint8_t preset){
  return preset==0?18U:(preset==2?50U:35U);
}
inline uint32_t responseBytes(uint8_t preset){return responseSeconds(preset)*24000U*2U;}
