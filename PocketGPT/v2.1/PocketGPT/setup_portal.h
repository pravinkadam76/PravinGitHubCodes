#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include "credential_rules.h"

namespace Provision {
constexpr uint32_t PORTAL_MS=10UL*60*1000;
constexpr uint32_t CONNECT_MS=25000;
static Credentials settings={};
static String setupPassword;
static bool configured=false;
static const IPAddress portalIP(192,168,4,1);
static const char *portalURL="http://192.168.4.1/";

static String randomHex(unsigned count) {
  String s; s.reserve(count*8);
  for(unsigned i=0;i<count;i++) {char b[9];snprintf(b,sizeof(b),"%08lx",(unsigned long)esp_random());s+=b;}
  return s;
}
static bool load() {
  Preferences p;
  if(!p.begin("pocketgpt",false))return false;
  configured=false;settings=Credentials{};
  if(p.getBytesLength("settings")==sizeof(settings) && p.getBytes("settings",&settings,sizeof(settings))==sizeof(settings))
    configured=validCredentials(settings);
  if(!configured)settings=Credentials{};
  setupPassword=p.getString("ap_pass","");
  if(setupPassword.length()!=16 || setupPassword.indexOf('\n')>=0){
    // Called after WiFi radio is enabled for hardware entropy.
    setupPassword=randomHex(2);
    if(p.putString("ap_pass",setupPassword)!=setupPassword.length()){p.end();return false;}
  }
  p.end();return true;
}
static bool store(const Credentials &candidate) {
  if(!validCredentials(candidate))return false;
  Preferences p;if(!p.begin("pocketgpt",false))return false;
  bool ok=p.putBytes("settings",&candidate,sizeof(candidate))==sizeof(candidate);
  p.end();if(ok){settings=candidate;configured=true;}return ok;
}
static String escapeHtml(const char *src) {
  String s;
  for(;*src;src++)switch(*src){
    case '&':s+="&amp;";break;case '<':s+="&lt;";break;case '>':s+="&gt;";break;
    case '"':s+="&quot;";break;case '\'':s+="&#39;";break;default:s+=*src;
  }return s;
}
static void secureHeaders(WebServer &server) {
  server.sendHeader("Cache-Control","no-store, max-age=0");
  server.sendHeader("Pragma","no-cache");
  server.sendHeader("X-Content-Type-Options","nosniff");
  server.sendHeader("X-Frame-Options","DENY");
  server.sendHeader("Referrer-Policy","no-referrer");
  server.sendHeader("Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
}
static bool localHost(WebServer &server) {
  String h=server.hostHeader();return h=="192.168.4.1" || h=="192.168.4.1:80";
}
static void redirect(WebServer &server) {
  secureHeaders(server);server.sendHeader("Location",portalURL,true);server.send(302,"text/plain","Open PocketGPT setup at 192.168.4.1");
}
static String page(const String &token) {
  String h;h.reserve(4600);
  h+=F(R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>PocketGPT Setup</title><style>
*{box-sizing:border-box}body{margin:0;background:#0b1220;color:#e9eff8;font:16px system-ui,sans-serif;padding:24px 14px}main{max-width:490px;margin:auto;background:#142033;border:1px solid #2e4158;border-radius:22px;padding:24px}h1{margin:0;font-size:30px;color:#5eead4;letter-spacing:-1px}h2{font-size:18px;margin:26px 0 12px}p,small{color:#a9b8cd;line-height:1.5}label{display:block;font-size:14px;margin:16px 0 6px}input:not([type=checkbox]){width:100%;padding:13px;background:#0d1727;color:#fff;border:1px solid #435672;border-radius:10px;font:inherit}button{width:100%;border:0;border-radius:12px;padding:15px;background:#5eead4;color:#07342e;font:700 16px system-ui;margin-top:22px}footer{text-align:center;margin-top:22px;font-size:12px;color:#a9b8cd}.status{border:1px solid #435672;border-radius:10px;padding:10px;font-size:13px}.check{display:flex;align-items:center;gap:8px}hr{border:0;border-top:1px solid #33455d;margin:24px 0}</style></head><body><main><h1>PocketGPT</h1><p>Personal AI voice assistant &middot; v2.1 Standalone</p><div class="status">)HTML");
  h+=configured?F("Settings saved. Update any field below."):F("First-time setup. Enter your network and new OpenAI key.");
  h+=F(R"HTML(</div><form method="post" action="/save" autocomplete="off"><input type="hidden" name="csrf" value=")HTML");h+=token;
  h+=F(R"HTML("><h2>Network configuration</h2><label for="ssid">Wi-Fi SSID (2.4 GHz)</label><input id="ssid" name="ssid" required maxlength="32" value=")HTML");h+=escapeHtml(settings.ssid);
  h+=F(R"HTML("><label for="password">Wi-Fi password</label><input type="password" id="password" name="password" maxlength="63" autocomplete="new-password" placeholder="Enter Wi-Fi password"><small>Leave blank to keep the saved password only when the SSID is unchanged.</small><label class="check"><input type="checkbox" name="open" value="1"> This is an open network (no password)</label><hr><h2>OpenAI configuration</h2><label for="api">OpenAI API key</label><input type="password" id="api" name="api" maxlength="512" autocomplete="new-password" placeholder="sk-...">)HTML");
  h+=configured?F("<small>A key is saved. Leave blank to keep it, or enter a replacement.</small>"):F("<small>Enter a new project key. It will never be displayed by this page.</small>");
  h+=F(R"HTML(<button type="submit">Save &amp; Restart</button></form><p><small>Setup runs only on the private PocketGPT hotspot. Your device will restart in station mode. If Wi-Fi fails, setup becomes available again.</small></p><footer>Developed for Pravin Kadam</footer></main></body></html>)HTML");
  return h;
}
// Call only when audio and the API session are stopped. The HTTP server is
// restricted to AP-only mode, never exposed to the normal local network.
static void runPortal() {
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false,false);
  WiFi.mode(WIFI_AP);
  char name[32];snprintf(name,sizeof(name),"PocketGPT-Setup-%04X",(unsigned)(ESP.getEfuseMac()&0xffff));
  if(!WiFi.softAPConfig(portalIP,portalIP,IPAddress(255,255,255,0)) || !WiFi.softAP(name,setupPassword.c_str(),1,0,1)){
    Serial.println("Setup AP failed");WiFi.mode(WIFI_OFF);return;
  }
  Serial.printf("\nSetup Wi-Fi: %s\nSetup Wi-Fi password: %s\nOpen: %s\n",name,setupPassword.c_str(),portalURL);
  const String token=randomHex(4);
  DNSServer dns;dns.start(53,"*",portalIP);
  WebServer server(80);bool saved=false;
  server.on("/",HTTP_GET,[&](){if(!localHost(server)){redirect(server);return;}secureHeaders(server);server.send(200,"text/html; charset=utf-8",page(token));});
  server.on("/save",HTTP_POST,[&](){
    secureHeaders(server);
    if(!localHost(server) || server.arg("csrf")!=token){server.send(403,"text/plain","Invalid setup request. Reopen http://192.168.4.1/");return;}
    String ssid=server.arg("ssid"),pass=server.arg("password"),key=server.arg("api");
    bool open=server.arg("open")=="1";
    if(!validSSID(ssid.c_str(),ssid.length())){server.send(400,"text/plain","SSID must be 1-32 bytes. Go back and correct it.");return;}
    if(open){pass="";}
    else if(!pass.length() && configured && ssid==settings.ssid && settings.password[0]){pass=settings.password;}
    else if(!pass.length()){server.send(400,"text/plain","Enter the Wi-Fi password or select open network. Go back.");return;}
    if(!validPassword(pass.c_str(),pass.length())){server.send(400,"text/plain","Password must be 8-63 printable ASCII characters. Go back.");return;}
    if(!key.length() && configured)key=settings.apiKey;
    if(!validAPIKey(key.c_str(),key.length())){server.send(400,"text/plain","Enter a valid-looking OpenAI key beginning sk-. Go back. Authentication is tested on the first question.");return;}
    Credentials candidate={};candidate.version=CREDENTIAL_VERSION;
    memcpy(candidate.ssid,ssid.c_str(),ssid.length());memcpy(candidate.password,pass.c_str(),pass.length());memcpy(candidate.apiKey,key.c_str(),key.length());
    if(!store(candidate)){server.send(500,"text/plain","Storage write failed. Settings were not confirmed saved.");return;}
    server.send(200,"text/html; charset=utf-8","<!doctype html><meta name='viewport' content='width=device-width, initial-scale=1'><title>Saved</title><h1>Settings saved</h1><p>PocketGPT is restarting. Reconnect your phone to your normal Wi-Fi. If the device cannot join the network, reconnect to its setup hotspot and correct the settings.</p>");saved=true;
  });
  server.onNotFound([&](){redirect(server);});
  server.begin();uint32_t start=millis();
  while(!saved && millis()-start<PORTAL_MS){dns.processNextRequest();server.handleClient();delay(5);}
  if(saved)delay(1600);
  server.stop();dns.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);
  if(saved)ESP.restart();
  Serial.println("Setup portal closed (10-minute timeout). Hold button during power-on to reopen.");
}
static void startStation(){
  WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);WiFi.setSleep(false);WiFi.begin(settings.ssid,settings.password);
}
static bool awaitStation(){
  uint32_t start=millis();while(WiFi.status()!=WL_CONNECTED && millis()-start<CONNECT_MS)delay(100);
  return WiFi.status()==WL_CONNECTED;
}
}
