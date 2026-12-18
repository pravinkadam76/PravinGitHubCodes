#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include "device_settings.h"

namespace Provision {
constexpr uint32_t PORTAL_MS=10UL*60*1000;
constexpr uint32_t CONNECT_MS=25000;
static Credentials settings={};
static VoiceSettings prefs=defaultVoiceSettings();
static String setupPassword;
static String lanPassword;
static bool configured=false;
static const IPAddress portalIP(192,168,4,1);
static const char *portalURL="http://192.168.4.1/";

static String randomHex(unsigned count){
  String s;s.reserve(count*8);
  for(unsigned i=0;i<count;i++){char b[9];snprintf(b,sizeof(b),"%08lx",(unsigned long)esp_random());s+=b;}
  return s;
}
static bool validAdminPassword(const String &value){
  if(value.length()!=24)return false;
  for(size_t i=0;i<value.length();i++){
    char c=value.c_str()[i];
    if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
  }
  return true;
}
static bool load(){
  Preferences p;
  if(!p.begin("pocketgpt",false))return false;
  configured=false;settings=Credentials{};prefs=defaultVoiceSettings();
  // New profile3 is authoritative. Preserve profile2 for rollback to v2.4.
  if(p.isKey("profile3")){
    DeviceProfile profile={};
    if(p.getBytesLength("profile3")==sizeof(profile) &&
       p.getBytes("profile3",&profile,sizeof(profile))==sizeof(profile) && validProfile(profile)){
      settings=profile.credentials;prefs=profile.preferences;configured=true;
    }else Serial.println("[NVS] Invalid profile3; setup required");
  }else if(p.isKey("profile2")){
    DeviceProfile profile={};
    if(p.getBytesLength("profile2")==sizeof(profile) &&
       p.getBytes("profile2",&profile,sizeof(profile))==sizeof(profile) &&
       profile.version==1 && profile.preferences.modelChoice==0){
      profile.version=PROFILE_VERSION;
      if(validProfile(profile)){
        settings=profile.credentials;prefs=profile.preferences;configured=true;
        if(p.putBytes("profile3",&profile,sizeof(profile))==sizeof(profile))
          Serial.println("[NVS] Migrated v2.4 profile; settings and original model retained");
        else Serial.println("[NVS] Migration not saved; using valid v2.4 profile");
      }
    }
    if(!configured)Serial.println("[NVS] Invalid v2.4 profile; setup required");
  }else if(p.getBytesLength("settings")==sizeof(settings) &&
           p.getBytes("settings",&settings,sizeof(settings))==sizeof(settings) && validCredentials(settings)){
    configured=true;
    DeviceProfile profile={};profile.version=PROFILE_VERSION;profile.credentials=settings;profile.preferences=prefs;
    if(p.putBytes("profile3",&profile,sizeof(profile))==sizeof(profile))
      Serial.println("[NVS] Migrated v2.3 credentials; volume 75% and original model");
    else Serial.println("[NVS] Migration not saved; using valid legacy credentials and defaults");
  }
  if(!configured)settings=Credentials{};
  setupPassword=p.getString("ap_pass","");
  if(setupPassword.length()!=16 || setupPassword.indexOf('\n')>=0){
    setupPassword=randomHex(2);
    if(p.putString("ap_pass",setupPassword)!=setupPassword.length()){p.end();return false;}
  }
  lanPassword=p.getString("lan_pass","");
  if(!validAdminPassword(lanPassword)){
    lanPassword=randomHex(3);
    if(!validAdminPassword(lanPassword) || p.putString("lan_pass",lanPassword)!=lanPassword.length()){
      lanPassword="";Serial.println("[LAN] Admin password not saved; dashboard disabled");
    }
  }
  p.end();return true;
}
static bool store(const Credentials &candidate,const VoiceSettings &next){
  DeviceProfile profile={};profile.version=PROFILE_VERSION;profile.credentials=candidate;profile.preferences=next;
  if(!validProfile(profile))return false;
  Preferences p;if(!p.begin("pocketgpt",false))return false;
  bool ok=p.putBytes("profile3",&profile,sizeof(profile))==sizeof(profile);
  p.end();if(ok){settings=candidate;prefs=next;configured=true;}return ok;
}
static String escapeHtml(const char *src){
  String s;
  for(;*src;src++)switch(*src){
    case '&':s+="&amp;";break;case '<':s+="&lt;";break;case '>':s+="&gt;";break;
    case '"':s+="&quot;";break;case '\'':s+="&#39;";break;default:s+=*src;
  }return s;
}
static void secureHeaders(WebServer &server,const String &nonce){
  server.sendHeader("Cache-Control","no-store, max-age=0");
  server.sendHeader("Pragma","no-cache");
  server.sendHeader("X-Content-Type-Options","nosniff");
  server.sendHeader("X-Frame-Options","DENY");
  server.sendHeader("Referrer-Policy","no-referrer");
  String csp="default-src 'none'; style-src 'unsafe-inline'; script-src 'nonce-";
  csp+=nonce;csp+="'; connect-src 'self'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'";
  server.sendHeader("Content-Security-Policy",csp);
}
static bool localHost(WebServer &server){
  String h=server.hostHeader();return h=="192.168.4.1" || h=="192.168.4.1:80";
}
static void redirect(WebServer &server,const String &nonce){
  secureHeaders(server,nonce);server.sendHeader("Location",portalURL,true);server.send(302,"text/plain","Open PocketGPT setup at 192.168.4.1");
}
static void appendModelSelector(String &h){
  h+=F("<label for=\"model\">Realtime AI model</label><select id=\"model\" name=\"model\">");
  for(unsigned i=0;i<MODEL_COUNT;i++){
    h+="<option value=\"";h+=String(i);h+="\"";
    if(i==prefs.modelChoice)h+=" selected";
    h+=">";h+=MODEL_CHOICES[i];
    if(i==3)h+=" (legacy; deprecated)";
    h+="</option>";
  }
  h+=F("</select><small>If the API reports model_not_found, select another model allowed by your OpenAI project and test the connection. Model prices differ; no automatic fallback.</small>");
}
static String page(const String &token,const String &nonce,const String &report){
  String h;h.reserve(9800);
  h+=F(R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>PocketGPT Setup</title><style>
*{box-sizing:border-box}html{color-scheme:dark}body{margin:0;background:#0b1220;color:#e9eff8;font:16px system-ui,sans-serif;padding:24px 14px}main{max-width:530px;margin:auto;background:#142033;border:1px solid #2e4158;border-radius:22px;padding:24px}h1{margin:0;font-size:32px;color:#5eead4;letter-spacing:-1px}h2{font-size:19px;margin:24px 0 12px}p,small{color:#a9b8cd;line-height:1.5}label{display:block;font-size:14px;margin:16px 0 6px}input:not([type=checkbox]):not([type=range]),select{width:100%;padding:13px;background:#0d1727;color:#fff;border:1px solid #435672;border-radius:10px;font:inherit}input[type=range]{width:100%;height:32px;accent-color:#5eead4}input[type=checkbox]{accent-color:#5eead4}.slider-label{display:flex;justify-content:space-between;align-items:center}output{color:#5eead4;font-variant-numeric:tabular-nums;font-weight:700}button{width:100%;border:0;border-radius:12px;padding:14px;background:#5eead4;color:#07342e;font:700 16px system-ui;margin-top:13px;cursor:pointer}button.secondary{background:#23354b;color:#e9eff8;border:1px solid #56708b}button:disabled{opacity:.6;cursor:wait}.status{border:1px solid #435672;border-radius:10px;padding:12px;font-size:14px;line-height:1.5;overflow-wrap:anywhere}.check{display:flex;align-items:center;gap:8px}hr{border:0;border-top:1px solid #33455d;margin:24px 0}a{color:#5eead4} #speaker-result{min-height:1.5em;display:block;margin:6px 0}footer{text-align:center;margin-top:24px;font-size:12px;color:#a9b8cd}</style></head><body><main><h1>PocketGPT</h1><p>Personal AI voice assistant &middot; v2.11</p><div class="status">)HTML");
  h+=configured?F("Saved configuration loaded. Change the settings below."):F("First-time setup. Enter your network and new API key.");
  h+=F("</div><h2>Normal Wi-Fi dashboard</h2>");
  if(validAdminPassword(lanPassword)){
    h+=F("<p>Once connected to your regular Wi-Fi, visit <a href=\"http://pocketgpt.local/\">pocketgpt.local</a> or its assigned IP address. Sign in as <code>admin</code> with this private dashboard password:</p><div class=\"status\"><code>");
    h+=escapeHtml(lanPassword.c_str());
    h+=F("</code></div><small>Keep this password private. It is different from the setup Wi-Fi password. The dashboard does not allow changes to Wi-Fi or API credentials.</small>");
  }else h+=F("<p>Dashboard unavailable: admin password could not be saved. Restart and try setup again.</p>");
  if(report.length()){h+=F("<p class=\"status\" role=\"status\">");h+=escapeHtml(report.c_str());h+=F("</p>");}
  h+=F(R"HTML(<form method="post" action="/save" autocomplete="off" id="settings"><input type="hidden" name="csrf" id="csrf" value=")HTML");h+=token;
  h+=F(R"HTML("><h2>Assistant &amp; audio</h2><label for="assistant_name">Assistant name</label><input id="assistant_name" name="assistant_name" required maxlength="32" value=")HTML");h+=escapeHtml(prefs.assistantName);
  h+=F(R"HTML("><label for="volume" class="slider-label">Speaker volume <output id="volume-value" for="volume">)HTML");h+=String(prefs.volume);h+=F(R"HTML(%</output></label><input type="range" id="volume" name="volume" min="0" max="100" step="1" value=")HTML");h+=String(prefs.volume);
  h+=F(R"HTML("><small>0% mutes the speaker. Reduce gain if speech distorts.</small><button type="button" class="secondary" id="test-speaker">Test speaker</button><small id="speaker-result" role="status" aria-live="polite"></small>
<label for="mic_gain" class="slider-label">Microphone sensitivity <output id="mic-value" for="mic_gain">)HTML");h+=String(prefs.micGain);h+=F(R"HTML(x</output></label><input type="range" id="mic_gain" name="mic_gain" min="1" max="4" step="1" value=")HTML");h+=String(prefs.micGain);
  h+=F(R"HTML("><small>2x works for normal speech; lower it if the recorded audio clips.</small><label for="voice">AI voice</label><select id="voice" name="voice">)HTML");
  for(size_t i=0;i<VOICE_COUNT;i++){
    h+="<option value=\"";h+=VOICE_CHOICES[i];h+="\"";
    if(!strcmp(VOICE_CHOICES[i],prefs.voice))h+=" selected";
    h+=">";h+=VOICE_CHOICES[i];h+="</option>";
  }
  h+=F("</select>");appendModelSelector(h);
  h+=F(R"HTML(<label for="response_length">Response length</label><select id="response_length" name="response_length">)HTML");
  const char *lengths[]={"Short — up to 12 seconds","Balanced — up to 18 seconds","Detailed — up to 24 seconds"};
  for(uint8_t i=0;i<3;i++){h+="<option value=\"";h+=String(i);h+="\"";if(i==prefs.responseLength)h+=" selected";h+=">";h+=lengths[i];h+="</option>";}
  h+=F(R"HTML(</select><small>Limits playback duration; longer replies may be clipped.</small><hr><h2>Wi-Fi network</h2><label for="ssid">Network name (2.4 GHz)</label><input id="ssid" name="ssid" required maxlength="32" value=")HTML");h+=escapeHtml(settings.ssid);
  h+=F(R"HTML("><label for="password">Wi-Fi password</label><input type="password" id="password" name="password" maxlength="63" autocomplete="new-password" placeholder="Enter Wi-Fi password"><small>Leave blank to retain the saved password when the network name is unchanged.</small><label class="check"><input type="checkbox" name="open" value="1")HTML");
  if(configured && !settings.password[0])h+=" checked";
  h+=F(R"HTML(> Open network (no password)</label><hr><h2>OpenAI API</h2><label for="api">OpenAI API key</label><input type="password" id="api" name="api" maxlength="512" autocomplete="new-password" placeholder="sk-...">)HTML");
  h+=configured?F("<small>A key is saved. Leave blank to keep it or enter a replacement.</small>"):F("<small>Enter your private project key.</small>");
  h+=F(R"HTML(<button type="submit">Save &amp; Restart</button><button type="submit" class="secondary" formaction="/api-test">Save &amp; Test API</button><p><small>The API test saves your settings, briefly switches to your Wi-Fi, opens a Realtime session without generating a reply, and restores this setup hotspot. Reconnect to it to see the result.</small></p></form><noscript><small>Use a regular browser with JavaScript enabled for the live speaker test and slider readouts.</small></noscript><footer>Developed for Pravin Kadam</footer></main><script nonce=")HTML");h+=nonce;
  h+=F(R"HTML(">
const V=document.getElementById('volume'),M=document.getElementById('mic_gain'),B=document.getElementById('test-speaker'),R=document.getElementById('speaker-result');
function labels(){document.getElementById('volume-value').textContent=V.value+'%';document.getElementById('mic-value').textContent=M.value+'x';}
V.addEventListener('input',labels);M.addEventListener('input',labels);labels();
B.addEventListener('click',async()=>{B.disabled=true;R.textContent='Playing test tone…';try{const data=new URLSearchParams();data.set('csrf',document.getElementById('csrf').value);data.set('volume',V.value);const r=await fetch('/speaker',{method:'POST',body:data,cache:'no-store'});R.textContent=await r.text();}catch(e){R.textContent='Could not reach device. Reconnect to its setup hotspot.';}finally{B.disabled=false;}});
</script></body></html>)HTML");
  return h;
}
// Both interfaces validate exactly the same non-secret audio fields.
static const char *parseVoiceSettings(WebServer &server,VoiceSettings &next){
  String name=server.arg("assistant_name"),voice=server.arg("voice"),volume=server.arg("volume"),gain=server.arg("mic_gain"),length=server.arg("response_length"),model=server.arg("model");
  unsigned v=0,g=0,l=0,m=0;
  if(!validName(name.c_str(),name.length()))return "Assistant name must be 1-32 bytes, without control characters or surrounding spaces.";
  if(voice.length()>=VOICE_CAP || strlen(voice.c_str())!=voice.length() || !isSupportedVoice(voice.c_str()))return "Unsupported AI voice.";
  if(!parseBoundedUInt(volume.c_str(),volume.length(),0,100,v))return "Volume must be 0-100.";
  if(!parseBoundedUInt(gain.c_str(),gain.length(),1,4,g))return "Microphone sensitivity must be 1-4.";
  if(!parseBoundedUInt(length.c_str(),length.length(),0,2,l))return "Unsupported response length.";
  if(!parseBoundedUInt(model.c_str(),model.length(),0,MODEL_COUNT-1,m))return "Unsupported Realtime model.";
  next=VoiceSettings{};next.modelChoice=(uint8_t)m;next.version=PREFS_VERSION;next.volume=(uint8_t)v;next.micGain=(uint8_t)g;next.responseLength=(uint8_t)l;
  memcpy(next.assistantName,name.c_str(),name.length());memcpy(next.voice,voice.c_str(),voice.length());
  return validVoiceSettings(next)?nullptr:"Invalid audio settings.";
}
// Parse a full submitted profile, using saved secrets only for untouched fields.
static const char *parseProfile(WebServer &server,Credentials &candidate,VoiceSettings &next){
  String ssid=server.arg("ssid"),pass=server.arg("password"),key=server.arg("api");
  bool open=server.arg("open")=="1";
  if(!validSSID(ssid.c_str(),ssid.length()))return "SSID must be 1-32 bytes.";
  if(open)pass="";
  else if(!pass.length() && configured && ssid==settings.ssid && settings.password[0])pass=settings.password;
  else if(!pass.length())return "Enter the Wi-Fi password or select open network.";
  if(!validPassword(pass.c_str(),pass.length()))return "Password must be 8-63 printable ASCII characters.";
  if(!key.length() && configured)key=settings.apiKey;
  if(!validAPIKey(key.c_str(),key.length()))return "Enter an OpenAI secret key beginning sk-.";
  candidate=Credentials{};candidate.version=CREDENTIAL_VERSION;
  memcpy(candidate.ssid,ssid.c_str(),ssid.length());memcpy(candidate.password,pass.c_str(),pass.length());memcpy(candidate.apiKey,key.c_str(),key.length());
  const char *error=parseVoiceSettings(server,next);
  if(error)return error;
  return validCredentials(candidate)?nullptr:"Invalid credentials.";
}
static void startStation(){
  WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);WiFi.setSleep(false);WiFi.begin(settings.ssid,settings.password);
}
static bool awaitStation(){
  uint32_t start=millis();while(WiFi.status()!=WL_CONNECTED && millis()-start<CONNECT_MS)delay(100);
  return WiFi.status()==WL_CONNECTED;
}
// Portal is AP-only. Only a bounded, explicit test temporarily activates STA,
// and while testing both the web and DNS listeners are stopped.
static void runPortal(bool (*speakerCheck)(uint8_t),String (*apiCheck)()){
  char name[32];snprintf(name,sizeof(name),"PocketGPT-Setup-%04X",(unsigned)(ESP.getEfuseMac()&0xffff));
  auto startAP=[&]()->bool{
    WiFi.setAutoReconnect(false);WiFi.disconnect(false,false);WiFi.mode(WIFI_AP);
    if(!WiFi.softAPConfig(portalIP,portalIP,IPAddress(255,255,255,0)) || !WiFi.softAP(name,setupPassword.c_str(),1,0,1)){
      Serial.println("[SETUP] AP failed");WiFi.mode(WIFI_OFF);return false;
    }return true;
  };
  if(!startAP())return;
  Serial.printf("\nSetup Wi-Fi: %s\nSetup Wi-Fi password: %s\nOpen: %s\n",name,setupPassword.c_str(),portalURL);
  const String token=randomHex(4),nonce=randomHex(4);
  String report;
  DNSServer dns;dns.start(53,"*",portalIP);
  WebServer server(80);bool saved=false,pendingTest=false,portalAlive=true;
  auto authorized=[&](){return localHost(server) && server.arg("csrf")==token;};
  server.on("/",HTTP_GET,[&](){if(!localHost(server)){redirect(server,nonce);return;}secureHeaders(server,nonce);server.send(200,"text/html; charset=utf-8",page(token,nonce,report));});
  server.on("/speaker",HTTP_POST,[&](){
    secureHeaders(server,nonce);
    if(!authorized()){server.send(403,"text/plain","Invalid setup request. Reopen the page.");return;}
    String volume=server.arg("volume");unsigned v=0;
    if(!parseBoundedUInt(volume.c_str(),volume.length(),0,100,v)){server.send(400,"text/plain","Invalid volume.");return;}
    bool ok=speakerCheck && speakerCheck((uint8_t)v);
    if(!ok){server.send(500,"text/plain","Speaker driver test failed.");return;}
    server.send(200,"text/plain",v?"Tone sent to speaker. Confirm it was audible.":"Volume is 0%; test was muted.");
  });
  auto saveAction=[&](bool test){
    secureHeaders(server,nonce);
    if(!authorized()){server.send(403,"text/plain","Invalid setup request. Reopen the page.");return;}
    Credentials candidate={};VoiceSettings next={};
    const char *error=parseProfile(server,candidate,next);
    if(error){server.send(400,"text/plain",String(error)+" Go back and correct the field.");return;}
    if(!store(candidate,next)){server.send(500,"text/plain","Storage write failed. Settings were not confirmed saved.");return;}
    if(test){
      server.send(200,"text/html; charset=utf-8","<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>API test</title><h1>Settings saved. Testing API...</h1><p>The setup Wi-Fi will temporarily disconnect. This test can take over a minute. Reconnect to the same PocketGPT setup hotspot when it returns, then <a href='http://192.168.4.1/'>open setup</a> to see the result.</p>");
      pendingTest=true;
    }else{
      server.send(200,"text/html; charset=utf-8","<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>Saved</title><h1>Settings saved</h1><p>PocketGPT is restarting. Reconnect to your regular Wi-Fi. If it cannot join the network, the setup hotspot will return.</p>");saved=true;
    }
  };
  server.on("/save",HTTP_POST,[&](){saveAction(false);});
  server.on("/api-test",HTTP_POST,[&](){saveAction(true);});
  server.onNotFound([&](){redirect(server,nonce);});
  server.begin();uint32_t start=millis();
  while(!saved && portalAlive && millis()-start<PORTAL_MS){
    dns.processNextRequest();server.handleClient();
    if(pendingTest){
      pendingTest=false;delay(1100);
      server.client().stop();server.stop();dns.stop();
      WiFi.softAPdisconnect(true);WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(false);WiFi.setSleep(false);WiFi.begin(settings.ssid,settings.password);
      Serial.println("[SETUP] Portal closed during station/API test");
      report=awaitStation()?(apiCheck?apiCheck():String("API test unavailable.")):String("Wi-Fi connection failed. Verify the network name and password.");
      WiFi.disconnect(false,false);WiFi.mode(WIFI_OFF);
      portalAlive=startAP();
      if(portalAlive){dns.start(53,"*",portalIP);server.begin();Serial.println("[SETUP] API test finished; reconnect to setup hotspot");}
      start=millis(); // allow user a fresh portal window to view result and restart
    }
    delay(5);
  }
  if(saved)delay(1500);
  server.stop();dns.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);
  if(saved)ESP.restart();
  Serial.println("[SETUP] Portal closed; hold button at power-on to reopen.");
}
}
