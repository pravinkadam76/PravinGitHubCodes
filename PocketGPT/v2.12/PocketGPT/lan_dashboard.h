#pragma once
#include "setup_portal.h"
#include "wake_settings.h"
#include <ESPmDNS.h>

// Normal STA only. No Wi-Fi/API credential endpoints on this listener.
// Handle on the Arduino loop, never from an I2S or network callback.
namespace Dashboard {
static WebServer server(80);
static const char *hostName="pocketgpt";
static bool active=false,mdnsActive=false,routesInstalled=false;
static String csrf,nonce,report;
static IPAddress boundIP;
static bool (*toneCheck)(uint8_t)=nullptr;
static String (*apiCheck)()=nullptr;
static void (*changed)()=nullptr;
static bool voiceAvailable=false;
enum class Action:uint8_t{None,Api,Restart};
static Action pending=Action::None;
static uint32_t executeAt=0;

static bool sameSubnet(IPAddress ip,IPAddress remote,IPAddress mask){
  bool nonzero=false,unicast=false;
  for(uint8_t i=0;i<4;i++){
    nonzero|=mask[i]!=0;unicast|=remote[i]!=0;
    if((ip[i]&mask[i])!=(remote[i]&mask[i]))return false;
  }
  return nonzero&&unicast&&remote[0]<224;
}
static bool validHost(const String &h,const IPAddress &ip){
  String address=ip.toString();
  return h==address || h==address+":80" || h=="pocketgpt.local" || h=="pocketgpt.local:80";
}
static bool eligible(){
  return Provision::configured && Provision::validAdminPassword(Provision::lanPassword) &&
    WiFi.getMode()==WIFI_STA && WiFi.status()==WL_CONNECTED &&
    WiFi.localIP()!=IPAddress(0,0,0,0);
}
static bool authorize(bool requireCsrf=false){
  Provision::secureHeaders(server,nonce);
  if(!active || !eligible() || WiFi.localIP()!=boundIP ||
     !validHost(server.hostHeader(),boundIP) || !sameSubnet(boundIP,server.client().remoteIP(),WiFi.subnetMask())){
    server.send(403,"text/plain","Local Wi-Fi access only.");return false;
  }
  // Never accept Basic auth over plain HTTP. Digest protects the password
  // in normal browser login but does NOT encrypt the traffic itself.
  String authorization=server.header("Authorization");
  if(strncmp(authorization.c_str(),"Digest ",7)!=0 ||
     !server.authenticate("admin",Provision::lanPassword.c_str())){
    server.requestAuthentication(DIGEST_AUTH,"PocketGPT","Sign in to PocketGPT.");return false;
  }
  if(requireCsrf && server.arg("csrf")!=csrf){
    server.send(403,"text/plain","Invalid or expired request. Reload the dashboard.");return false;
  }
  return true;
}
static String statusText(){
  String s;s.reserve(500);
  s+="Connection: Wi-Fi connected\nIP: ";s+=WiFi.localIP().toString();
  s+="\nWi-Fi signal: ";s+=String(WiFi.RSSI());s+=" dBm\nFree memory: ";s+=String(ESP.getFreeHeap()/1024);s+=" KiB";
  s+="\nUptime: ";s+=String(millis()/1000);s+=" seconds\nVoice assistant: ";
  s+=MicPrivacy::muted?"Microphone muted":voiceAvailable?"Ready when green":"Unavailable; check storage or turn limit";
  s+="\nRealtime model: ";s+=selectedModel(Provision::prefs);
  s+="\nWake phrase: ";s+=Wake::status();if(!MicPrivacy::muted)s+=Wake::diagnosticsText();
  s+="\nAPI test / action: ";s+=report.length()?report:"Not run";
  return s;
}
static void sendStatus(int code=200){
  server.sendHeader("X-Mic-State",MicPrivacy::state());
  server.send(code,"text/plain; charset=utf-8",statusText());
}
static String page(){
  using namespace Provision;
  String h;h.reserve(19000);
  h+=F(R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>PocketGPT</title><style>
*{box-sizing:border-box}html{color-scheme:dark}body{margin:0;background:#0b1220;color:#e9eff8;font:16px system-ui,sans-serif;padding:26px 14px}main{max-width:620px;margin:auto}header{margin:4px 0 24px}h1{font-size:36px;letter-spacing:-1.5px;margin:0;color:#5eead4}h2{font-size:20px;margin:0 0 16px}p,small{color:#a9b8cd;line-height:1.5}header p{margin:4px 0}section{background:#142033;border:1px solid #2e4158;border-radius:18px;padding:20px;margin:14px 0}label{display:block;margin:18px 0 7px;font-size:14px}input:not([type=range]),select{width:100%;border:1px solid #435672;border-radius:10px;background:#0d1727;color:#fff;padding:12px;font:inherit}input[type=range]{width:100%;accent-color:#5eead4;height:32px}.sl{display:flex;justify-content:space-between;align-items:center}output{color:#5eead4;font-weight:700}button{border:0;border-radius:10px;padding:13px 16px;font:700 15px system-ui;background:#5eead4;color:#07342e;cursor:pointer;margin:12px 0 2px;width:100%}button.secondary{background:#23354b;color:#e9eff8;border:1px solid #56708b}button:disabled{opacity:.6;cursor:wait}pre{white-space:pre-wrap;overflow-wrap:anywhere;font:14px/1.7 system-ui;margin:0;color:#d0dbea}#connect{font-size:13px;color:#a9b8cd;margin-top:8px}#result{display:block;min-height:1.5em;margin:6px 0}footer{font-size:12px;text-align:center;color:#a9b8cd;margin:25px 0}
#mic-panel{padding:16px 20px}#mic-panel form{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
#mic-panel button{margin:0;width:auto;min-height:44px;flex:1 0 118px}#mic-panel small{display:block;margin-top:10px}
#mic-panel strong{display:flex;align-items:center;gap:10px;flex:4 1 190px;color:#5eead4;font-size:18px}
#mic-panel svg{width:26px;height:26px;flex:none}
#mic-panel[data-mic=on] .slash{display:none}
#mic-panel[data-mic=muted],#mic-panel[data-mic=temporary]{border-color:#bb596b;background:#2b1b29}
#mic-panel[data-mic=muted] strong,#mic-panel[data-mic=temporary] strong{color:#ffa7b4}
#mic-panel[data-mic=muted] button,#mic-panel[data-mic=temporary] button{background:#ffe3e6;color:#59152b}
#mic-panel[data-mic=unknown] strong{color:#ffcf79}
#mic-panel[data-mic=unknown] svg{visibility:hidden}
#mic-panel[data-mic=temporary] small{color:#ffcf79}
button:focus-visible{outline:3px solid white;outline-offset:3px}
</style></head><body><main><header><h1>PocketGPT</h1><p>Personal voice assistant &middot; v2.12</p></header><section id="mic-panel" data-mic=")HTML");
  h+=MicPrivacy::state();
  h+=F(R"HTML("><form method="post" action="/microphone" id="mic-form"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><strong role="status" aria-live="polite"><svg viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><rect x="9" y="2" width="6" height="13" rx="3"/><path d="M5 10v2a7 7 0 0 0 14 0v-2M12 19v3M8 22h8"/><path class="slash" d="M2 2l20 20"/></svg><span id="mic-label">)HTML");
  h+=MicPrivacy::muted?"Mic muted":"Mic enabled";
  h+=F(R"HTML(</span></strong><button id="mic-button" type="submit" name="muted" aria-describedby="mic-help" value=")HTML");
  h+=MicPrivacy::muted?"0\">Unmute mic":"1\">Mute mic";
  h+=F(R"HTML(</button></form><small id="mic-help" aria-live="polite">)HTML");
  h+=!MicPrivacy::saved?"Temporary mute only. Storage failed. Check after restart.":MicPrivacy::muted?
    "Solid red LED. Wake listening and push-to-talk are off.":"Mute stops wake listening and push-to-talk. The speaker stays available.";
  h+=F(R"HTML(</small></section><section><h2>Device status</h2><pre id="status">)HTML");
  h+=escapeHtml(statusText().c_str());
  h+=F(R"HTML(</pre><div id="connect">Status refreshes automatically when the device responds.</div><small>Controls pause while recording, connecting, or playing a reply.</small></section><section><h2>Assistant &amp; audio</h2><form method="post" action="/save" autocomplete="off"><input type="hidden" name="csrf" id="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><label for="assistant_name">Assistant name</label><input name="assistant_name" id="assistant_name" maxlength="32" required value=")HTML");h+=escapeHtml(prefs.assistantName);
  h+=F(R"HTML("><label class="sl" for="volume">Speaker volume <output id="v">)HTML");h+=String(prefs.volume);
  h+=F(R"HTML(%</output></label><input type="range" min="0" max="100" name="volume" id="volume" value=")HTML");h+=String(prefs.volume);
  h+=F(R"HTML("><small>0% mutes the speaker. Reduce volume if audio distorts.</small><button type="button" class="secondary" id="tone">Test speaker</button><small id="result" role="status" aria-live="polite"></small><label class="sl" for="mic_gain">Microphone sensitivity <output id="g">)HTML");h+=String(prefs.micGain);
  h+=F(R"HTML(x</output></label><input type="range" min="1" max="4" id="mic_gain" name="mic_gain" value=")HTML");h+=String(prefs.micGain);
  h+=F(R"HTML("><label for="voice">AI voice</label><select id="voice" name="voice">)HTML");
  for(size_t i=0;i<VOICE_COUNT;i++){
    h+="<option value=\"";h+=VOICE_CHOICES[i];h+="\"";
    if(!strcmp(prefs.voice,VOICE_CHOICES[i]))h+=" selected";
    h+=">";h+=VOICE_CHOICES[i];h+="</option>";
  }
  h+=F("</select>");appendModelSelector(h);
  h+=F(R"HTML(<label for="response_length">Response length</label><select name="response_length" id="response_length">)HTML");
  const char *lengths[]={"Short — up to 12 seconds","Balanced — up to 18 seconds","Detailed — up to 24 seconds"};
  for(unsigned i=0;i<3;i++){h+="<option value=\"";h+=String(i);h+="\"";if(i==prefs.responseLength)h+=" selected";h+=">";h+=lengths[i];h+="</option>";}
  h+=F(R"HTML(</select><small>Longer replies may be clipped by the selected playback cap.</small><button type="submit">Save settings</button></form></section><section><h2>Hey PocketGPT</h2><p>Local, speaker-dependent experimental wake detection. Enroll your own voice before enabling it. Mute pauses all microphone functions.</p><pre id="wake-status">)HTML");h+=escapeHtml(Wake::status().c_str());
  h+=F(R"HTML(</pre><form method="post" action="/wake-enroll"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary needs-mic")HTML");if(MicPrivacy::muted)h+=" disabled";h+=F(R"HTML(>Enroll / retrain wake phrase</button></form><small>After pressing this button, hold the physical button, remain quiet until the blue LED, say "Hey PocketGPT" once, and keep holding through a short pause. Release and repeat three times. If training succeeds, reload this page and enable detection.</small><form method="post" action="/wake-config"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><label for="wake">Activation mode</label><select name="enabled" id="wake"><option value="0")HTML");
  if(!Wake::model.enabled)h+=" selected";h+=F(R"HTML(>Push-to-talk only</option><option value="1")HTML");if(Wake::model.enabled)h+=" selected";
  h+=F(R"HTML(>Wake phrase + push-to-talk</option></select><label for="sensitivity">Wake sensitivity</label><select name="sensitivity" id="sensitivity">)HTML");
  const char *sens[]={"Strict","Balanced","Sensitive"};
  for(unsigned i=0;i<3;i++){h+="<option value=\"";h+=String(i);h+="\"";if(i==Wake::model.sensitivity)h+=" selected";h+=">";h+=sens[i];h+="</option>";}
  h+=F(R"HTML(</select><button type="submit">Save wake settings</button></form><form method="post" action="/wake-cancel"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary">Cancel enrollment</button></form><form method="post" action="/wake-clear" id="wake-clear"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary">Delete saved voice templates</button></form><form method="post" action="/wake-test"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary needs-mic")HTML");if(MicPrivacy::muted)h+=" disabled";h+=F(R"HTML(>60-second local wake test</button></form><small>Detects your phrase and plays a test tone without sending an automatic API request. Live status above reports microphone level, candidates, match score and threshold. Your saved activation mode resumes at the end.</small><form method="post" action="/wake-test-stop"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary">End local wake test</button></form><small>Stored features stay on this device, not in OpenAI. After the acknowledgement tone, ask your question and pause for 1.5 seconds. False activations are possible; disable hands-free mode if unwanted.</small></section><section><h2>Device controls</h2><form method="post" action="/api-test"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary">Test OpenAI connection</button></form><small>Uses saved settings. Tests the Realtime session, not generation credits. The browser may be temporarily unresponsive.</small><form method="post" action="/restart" id="restart"><input type="hidden" name="csrf" value=")HTML");h+=csrf;
  h+=F(R"HTML("><button class="secondary">Restart device</button></form></section><section><h2>Network &amp; API credentials</h2><p>For security, change your Wi-Fi network or secret API key only in the private setup hotspot. Hold the front button at power-on for three seconds and open <strong>http://192.168.4.1/</strong> while connected to that hotspot.</p><small>Local dashboard uses HTTP Digest login, not HTTPS. Use only on your trusted private network.</small></section><footer>Developed for Pravin Kadam</footer></main><script nonce=")HTML");h+=nonce;
  h+=F(R"HTML(">
const V=document.getElementById('volume'),G=document.getElementById('mic_gain'),T=document.getElementById('tone'),R=document.getElementById('result'),S=document.getElementById('status'),C=document.getElementById('connect');
V.oninput=()=>document.getElementById('v').textContent=V.value+'%';G.oninput=()=>document.getElementById('g').textContent=G.value+'x';
document.getElementById('restart').onsubmit=()=>confirm('Restart PocketGPT now?');
document.getElementById('wake-clear').onsubmit=()=>confirm('Delete your enrolled wake templates?');
T.onclick=async()=>{T.disabled=true;R.textContent='Playing test tone…';try{let b=new URLSearchParams({csrf:document.getElementById('csrf').value,volume:V.value});let r=await fetch('/speaker',{method:'POST',body:b,cache:'no-store'});R.textContent=await r.text();}catch(e){R.textContent='Device busy or unavailable.';}finally{T.disabled=false;}};
const panel=document.getElementById('mic-panel'),button=document.getElementById('mic-button'),help=document.getElementById('mic-help'),label=document.getElementById('mic-label');
let busy=false,revision=0;
function micState(state,warning=''){
 const muted=state==='muted'||state==='temporary',unknown=state==='unknown';
 panel.dataset.mic=state;
 label.textContent=unknown?'Status unknown':muted?'Mic muted':'Mic enabled';
 button.value=muted?'0':'1';
 button.textContent=muted?'Unmute mic':'Mute mic';
 help.textContent=warning||(unknown?'Check the LED. Waiting for device status.':state==='temporary'?'Temporary mute only. Storage failed. Check after restart.':muted?'Solid red LED. Wake listening and push-to-talk are off.':'Mute stops wake listening and push-to-talk. The speaker stays available.');
 document.querySelectorAll('.needs-mic').forEach(b=>b.disabled=muted||unknown);
}
async function refresh(change){
 if(busy||(!change&&(document.hidden||T.disabled)))return;
 const id=++revision,a=new AbortController(),timer=setTimeout(()=>a.abort(),change?30000:4500);
 if(change){
  busy=true;button.disabled=true;button.textContent='Waiting…';
  label.textContent='Pending';
  panel.dataset.mic='unknown';
  help.textContent='Waiting for PocketGPT. A recording in progress can finish first.';
 }
 try{
  const opt={cache:'no-store',signal:a.signal};
  if(change){opt.method='POST';opt.body=new URLSearchParams({csrf:document.getElementById('csrf').value,muted:button.value,ajax:'1'});}
  const r=change?await fetch('/microphone',opt):await fetch('/status',opt);
  const state=r.headers.get('X-Mic-State'),body=await r.text();
  if(id!==revision)return;
  if(!['on','muted','temporary'].includes(state))throw Error();
  S.textContent=body;
  const line=body.split('\n').find(l=>l.startsWith('Wake phrase: '));
  if(line)document.getElementById('wake-status').textContent=line.slice(13);
  micState(state,!r.ok&&state==='muted'?'Could not save. Microphone remains muted.':'');
  C.textContent='Updated just now';
 }catch(e){
  if(id===revision){
   micState('unknown');C.textContent='Device unavailable or login expired. Check the LED and reload.';
   S.textContent='Waiting for device status…';
  }
 }finally{clearTimeout(timer);if(change){busy=false;button.disabled=false;}}
}
document.getElementById('mic-form').onsubmit=e=>{e.preventDefault();refresh(true);};
async function poll(){await refresh(false);setTimeout(poll,10000);}
document.addEventListener('visibilitychange',()=>{if(!document.hidden)refresh(false);});
setTimeout(poll,10000);
</script></body></html>)HTML");
  return h;
}
static void back(){
  server.sendHeader("Location","/",true);server.send(303,"text/plain","Return to dashboard.");
}
static bool idleAction(){
  if(pending!=Action::None){server.send(409,"text/plain","Another device action is pending. Please wait.");return false;}
  return true;
}
static void installRoutes(){
  if(routesInstalled)return;
  routesInstalled=true;
  server.on("/",HTTP_GET,[](){if(authorize())server.send(200,"text/html; charset=utf-8",page());});
  server.on("/status",HTTP_GET,[](){if(authorize())sendStatus();});
  server.on("/microphone",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    String v=server.arg("muted");
    if(v!="1"&&v!="0"){server.send(400,"text/plain","Choose mute or unmute.");return;}
    if(v=="1")Wake::pauseForMute();
    bool ok=MicPrivacy::apply(v=="1",changed);
    if(server.arg("ajax")=="1"){sendStatus(ok?200:500);return;}
    if(!ok){server.send(500,"text/plain","Microphone remains muted. Could not save. Check the dashboard before restarting.");return;}
    back();
  });
  server.on("/save",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    // Reject explicit credential fields; this server must never store new secrets.
    if(server.hasArg("ssid")||server.hasArg("password")||server.hasArg("api")||server.hasArg("open")){
      server.send(400,"text/plain","Change credentials using the private setup hotspot.");return;
    }
    VoiceSettings next={};const char *err=Provision::parseVoiceSettings(server,next);
    if(err){server.send(400,"text/plain",err);return;}
    if(!Provision::store(Provision::settings,next)){server.send(500,"text/plain","Settings could not be saved.");return;}
    if(changed)changed();report="Settings saved. New preferences will apply to the next request.";back();
  });
  server.on("/wake-enroll",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    if(MicPrivacy::muted){server.send(409,"text/plain","Unmute the microphone first.");return;}
    if(!voiceAvailable){server.send(503,"text/plain","Voice hardware not ready.");return;}
    Wake::beginEnrollment();if(changed)changed();back();
  });
  server.on("/wake-config",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    String en=server.arg("enabled"),sense=server.arg("sensitivity");unsigned v=0,s=0;
    if(!parseBoundedUInt(en.c_str(),en.length(),0,1,v)||!parseBoundedUInt(sense.c_str(),sense.length(),0,2,s)){
      server.send(400,"text/plain","Invalid wake settings.");return;
    }
    if(Wake::enrolling||(v&&Wake::model.count!=3)){server.send(409,"text/plain","Complete or cancel enrollment first; a saved model is required.");return;}
    if(!Wake::configure(v!=0,(uint8_t)s)){server.send(500,"text/plain","Could not save wake settings.");return;}
    if(changed)changed();back();
  });
  server.on("/wake-cancel",HTTP_POST,[](){if(authorize(true)&&idleAction()){Wake::cancel("Enrollment cancelled; previous model retained.");back();}});
  server.on("/wake-test",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    if(MicPrivacy::muted){server.send(409,"text/plain","Unmute the microphone first.");return;}
    if(!voiceAvailable||!Wake::beginTest()){server.send(409,"text/plain","Complete enrollment and ensure the microphone is ready first.");return;}
    Wake::notice="Local test started. Wait one second, then say Hey PocketGPT and pause.";
    if(changed)changed();back();
  });
  server.on("/wake-test-stop",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    Wake::endTest();if(changed)changed();back();
  });
  server.on("/wake-clear",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    if(!Wake::clear()){server.send(500,"text/plain","Could not remove templates.");return;}
    if(changed)changed();back();
  });
  server.on("/speaker",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    String volume=server.arg("volume");unsigned v=0;
    if(!parseBoundedUInt(volume.c_str(),volume.length(),0,100,v)){server.send(400,"text/plain","Invalid volume.");return;}
    if(!toneCheck||!toneCheck((uint8_t)v)){server.send(500,"text/plain","Speaker driver test failed.");return;}
    server.send(200,"text/plain",v?"Tone sent. Confirm that it was audible.":"Volume is 0%; test was muted.");
  });
  server.on("/api-test",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    if(!apiCheck){server.send(503,"text/plain","API test unavailable.");return;}
    report="API test queued. Please wait; status will update after the test.";
    pending=Action::Api;executeAt=millis()+1200;back();
  });
  server.on("/restart",HTTP_POST,[](){
    if(!authorize(true)||!idleAction())return;
    pending=Action::Restart;executeAt=millis()+1200;
    report="Restart scheduled.";
    server.send(200,"text/html; charset=utf-8","<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>Restarting</title><h1>Restarting PocketGPT</h1><p>Wait for the steady green or muted red LED, then <a href='/'>reopen the dashboard</a>.</p>");
  });
  server.onNotFound([](){if(authorize())server.send(404,"text/plain","Not found.");});
  // Authorization is a built-in WebServer collected header.
}
static void stop(){
  if(active){server.client().stop();server.stop();}
  if(mdnsActive)MDNS.end();
  active=false;mdnsActive=false;pending=Action::None;csrf="";nonce="";report="";
}
static void service(bool canSpeak,bool (*tone)(uint8_t),String (*api)(),void (*onChanged)()){
  if(!eligible()){stop();return;}
  if(active&&boundIP!=WiFi.localIP())stop();
  if(!active){
    boundIP=WiFi.localIP();toneCheck=tone;apiCheck=api;changed=onChanged;
    csrf=Provision::randomHex(4);nonce=Provision::randomHex(4);
    if(csrf.length()!=32||nonce.length()!=32)return;
    installRoutes();server.begin();active=true;
    mdnsActive=MDNS.begin(hostName);
    if(mdnsActive)MDNS.addService("http","tcp",80);
    Serial.printf("[LAN] Dashboard: http://%s/ (username admin)\n",boundIP.toString().c_str());
    if(mdnsActive)Serial.println("[LAN] Alternate URL: http://pocketgpt.local/");
  }
  voiceAvailable=canSpeak;
  server.handleClient();
  if(pending==Action::None || (int32_t)(millis()-executeAt)<0)return;
  Action action=pending;pending=Action::None;
  if(action==Action::Restart){
    if(changed)changed();stop();delay(100);ESP.restart();
  }else if(action==Action::Api){
    report="Running API session check...";
    report=apiCheck?apiCheck():String("API test unavailable.");
    Serial.println("[LAN] API test complete; view dashboard");
  }
}
static void noteModelError(){
  if(active){
    report="Model not found or unavailable to this project: ";report+=selectedModel(Provision::prefs);
    report+=". Choose an allowed Realtime model and test API access.";
  }
}
static bool actionPending(){return pending!=Action::None;}
}
