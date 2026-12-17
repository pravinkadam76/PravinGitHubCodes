#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "wake_core.h"
namespace Wake {
static WakeCore::Model model=WakeCore::emptyModel(), staged={};
static bool enrolling=false;
static uint32_t expires=0;
static String notice="Enroll three repetitions of Hey PocketGPT to enable wake detection.";
static bool save(WakeCore::Model &m){
  m.checksum=WakeCore::checksum(m);
  if(!WakeCore::valid(m))return false;
  Preferences p;if(!p.begin("pocketgpt",false))return false;
  bool ok=p.putBytes("wake6",&m,sizeof(m))==sizeof(m);p.end();
  if(ok)model=m;
  return ok;
}
static void load(){
  model=WakeCore::emptyModel();Preferences p;
  if(!p.begin("pocketgpt",false))return;
  if(p.getBytesLength("wake6")==sizeof(model)){
    WakeCore::Model read={};
    if(p.getBytes("wake6",&read,sizeof(read))==sizeof(read)&&WakeCore::valid(read))model=read;
  }
  p.end();
  if(model.count==3)notice="Wake phrase enrolled. Enable or disable hands-free mode below.";
}
static void cancel(const char *msg){enrolling=false;memset(&staged,0,sizeof(staged));notice=msg;}
static void checkTimeout(){if(enrolling&&(int32_t)(millis()-expires)>=0)cancel("Enrollment expired. Previous saved model retained.");}
static void beginEnrollment(){
  staged=WakeCore::emptyModel();staged.enabled=0;staged.sensitivity=model.sensitivity;
  enrolling=true;expires=millis()+120000;
  notice="Enrollment started. Hold the device button, say Hey PocketGPT once, release. Repeat three times.";
}
static void add(const WakeCore::Phrase &p){
  if(!enrolling||staged.count>=3)return;
  if(p.length<WakeCore::MIN_FRAMES||p.length>WakeCore::MAX_FRAMES){notice="Sample not accepted. Say the complete phrase clearly in one breath.";return;}
  staged.samples[staged.count++]=p;
  expires=millis()+120000;
  if(staged.count<3){notice=String("Sample ")+String(staged.count)+"/3 saved in RAM. Hold the button for the next sample.";return;}
  if(!WakeCore::consistent(staged)){cancel("Samples too different. Enrollment discarded; try again in a quiet room.");return;}
  // Enrollment deliberately never activates hands-free mode until explicitly enabled.
  if(!save(staged)){cancel("Could not store voice features. Previous model retained.");return;}
  cancel("Three samples enrolled. Reload dashboard and select Enable wake word.");
}
static bool configure(bool enable,uint8_t sensitivity){
  if(enrolling||sensitivity>2||(enable&&model.count!=3))return false;
  WakeCore::Model next=model;next.enabled=enable;next.sensitivity=sensitivity;
  if(!save(next))return false;
  notice=enable?"Hands-free wake detection enabled.":"Hands-free wake detection disabled; button still works.";
  return true;
}
static bool clear(){
  WakeCore::Model next=WakeCore::emptyModel();
  if(!save(next))return false;
  cancel("Voice templates cleared. Push-to-talk only.");return true;
}
static String status(){
  checkTimeout();String s;
  if(enrolling){s="Enrollment ";s+=String(staged.count);s+="/3. ";}
  else if(model.count!=3)s="Not enrolled. ";
  else s=model.enabled?"Enabled. ":"Enrolled, disabled. ";
  s+=notice;return s;
}
}
