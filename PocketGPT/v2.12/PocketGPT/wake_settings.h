#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "wake_core.h"
#include "mic_privacy.h"
namespace Wake {
static WakeCore::Model model=WakeCore::emptyModel(), staged={};
static bool enrolling=false;
static bool testActive=false;
static uint32_t testExpires=0;
static float templateCalibration=0;
struct Diagnostics{
  uint32_t blocks=0,readErrors=0,gaps=0,candidates=0,rejectedShort=0,rejectedLong=0,matches=0;
  unsigned level=0,peak=0,noise=0,gate=0,frames=0,lastPhraseFrames=0;
  bool micActive=false,calibrating=false,collecting=false,hasScore=false;
  WakeCore::MatchInfo last={};
};
static Diagnostics diag;
static void clearDiagnostics(){diag=Diagnostics{};}
static void refreshCalibration(){
  templateCalibration=model.count==3?WakeCore::calibration(model):0;
}
static bool wantsMic(){return !MicPrivacy::muted&&model.count==3&&(model.enabled||testActive)&&!enrolling;}
static bool beginTest(){
  if(MicPrivacy::muted||enrolling||model.count!=3)return false;
  clearDiagnostics();testActive=true;testExpires=millis()+60000;
  return true;
}

static uint32_t expires=0;
static String notice="Enroll three repetitions of Hey PocketGPT to enable wake detection.";
static bool save(WakeCore::Model &m){
  m.checksum=WakeCore::checksum(m);
  if(!WakeCore::valid(m))return false;
  Preferences p;if(!p.begin("pocketgpt",false))return false;
  bool ok=p.putBytes("wake6",&m,sizeof(m))==sizeof(m);p.end();
  if(ok){model=m;refreshCalibration();}
  return ok;
}
static void load(){
  model=WakeCore::emptyModel();Preferences p;
  if(!p.begin("pocketgpt",false))return;
  if(p.getBytesLength("wake6")==sizeof(model)){
    WakeCore::Model read={};
    if(p.getBytes("wake6",&read,sizeof(read))==sizeof(read)&&WakeCore::valid(read))model=read;
  }
  p.end();refreshCalibration();
  if(model.count==3)notice="Saved wake templates loaded. Enable, test or retrain below.";
}
static void cancel(const char *msg){enrolling=false;memset(&staged,0,sizeof(staged));notice=msg;}
static void checkTimeout(){
  if(enrolling&&(int32_t)(millis()-expires)>=0)cancel("Enrollment expired. Previous saved model retained.");
  if(testActive&&(int32_t)(millis()-testExpires)>=0){
    testActive=false;notice="Local test finished. Previous activation mode resumed.";
  }
}
static void endTest(){testActive=false;notice="Local test ended. Previous activation mode resumed.";}

static void pauseForMute(){
  if(enrolling)cancel("Enrollment cancelled. Saved samples retained.");
  if(testActive)endTest();
  clearDiagnostics();
}
static void beginEnrollment(){
  if(MicPrivacy::muted)return;
  testActive=false;clearDiagnostics();staged=WakeCore::emptyModel();staged.enabled=0;staged.sensitivity=model.sensitivity;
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
  testActive=false;clearDiagnostics();
  notice=enable?"Hands-free wake detection enabled.":"Hands-free wake detection disabled; button still works.";
  return true;
}
static bool clear(){
  WakeCore::Model next=WakeCore::emptyModel();
  if(!save(next))return false;
  testActive=false;clearDiagnostics();cancel("Voice templates cleared. Push-to-talk only.");return true;
}
static String status(){
  if(MicPrivacy::muted)return "Paused while microphone is muted.";
  checkTimeout();String s;
  if(enrolling){s="Enrollment ";s+=String(staged.count);s+="/3. ";}
  else if(testActive)s="LOCAL TEST (no wake-triggered API calls). ";
  else if(model.count!=3)s="Not enrolled. ";
  else s=model.enabled?"Enabled. ":"Enrolled, disabled. ";
  s+=notice;return s;
}
static String diagnosticsText(){
  char b[280];
  String s;
  snprintf(b,sizeof(b),"\nDetector: %s | microphone frames: %lu | read errors: %lu | gaps: %lu",
    !diag.micActive?"paused":diag.calibrating?"calibrating":diag.collecting?"capturing":"listening",
    (unsigned long)diag.blocks,(unsigned long)diag.readErrors,(unsigned long)diag.gaps);s+=b;
  snprintf(b,sizeof(b),"\nMic level: %u | peak: %u | noise: %u | gate: %u | segment: %u frames",
    diag.level,diag.peak,diag.noise,diag.gate,diag.frames);s+=b;
  snprintf(b,sizeof(b),"\nCandidates: %lu | matches: %lu | short: %lu | long: %lu",
    (unsigned long)diag.candidates,(unsigned long)diag.matches,(unsigned long)diag.rejectedShort,(unsigned long)diag.rejectedLong);s+=b;
  if(model.count==3){
    snprintf(b,sizeof(b),"\nTemplates: %u/%u/%u frames | calibration: %.1f | threshold: %.1f",
      model.samples[0].length,model.samples[1].length,model.samples[2].length,templateCalibration,WakeCore::limit(model,templateCalibration));s+=b;
  }
  if(diag.hasScore){
    snprintf(b,sizeof(b),"\nLast candidate: %u frames | score: %.1f / limit %.1f | %s (lower is better)",
      diag.lastPhraseFrames,diag.last.score,diag.last.threshold,diag.last.matched?"MATCH":"REJECT");s+=b;
  }
  return s;
}
}

