#pragma once
#include <Preferences.h>

// Owned by the Arduino loop. A separate NVS key preserves existing voice
// settings, wake templates and the older profile layout across upgrades.
namespace MicPrivacy {
static bool muted=true, saved=false, waitForRelease=false;
static const char *key="micMute";
static const uint8_t MUTED_VALUE=0xa5, ENABLED_VALUE=0x5a;
static const char *state(){return !muted?"on":saved?"muted":"temporary";}
static void load(){
  muted=true;saved=false;waitForRelease=false;
  Preferences p;
  if(!p.begin("pocketgpt",false))return;
  if(!p.isKey(key)){
    muted=false;saved=true; // first install or upgrade from v2.11
  }else{
    uint8_t value=0;
    if(p.getBytesLength(key)==1 && p.getBytes(key,&value,1)==1 &&
       (value==ENABLED_VALUE||value==MUTED_VALUE)){
      muted=(value==MUTED_VALUE);saved=true;
    }
  }
  p.end();
}
static bool store(bool mute){
  Preferences p;
  if(!p.begin("pocketgpt",false))return false;
  const uint8_t value=mute?MUTED_VALUE:ENABLED_VALUE;
  bool ok=p.putBytes(key,&value,1)==1;
  p.end();return ok;
}
// A failed mute write still silences capture for this boot. A failed unmute
// must never enable capture. Repeated requests specify a state, not a flip.
static bool apply(bool mute,void (*onChange)()){
  if(mute==muted && saved)return true;
  if(mute){
    muted=true;
    if(onChange)onChange();
    saved=store(true);
    return saved;
  }
  if(!store(false))return false;
  muted=false;saved=true;waitForRelease=true;
  if(onChange)onChange();
  return true;
}
static bool blocked(bool pressed){
  if(!pressed)waitForRelease=false;
  return muted||waitForRelease;
}
}
