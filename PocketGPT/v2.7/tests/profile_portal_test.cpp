#include "../PocketGPT/setup_portal.h"
#include <assert.h>
#include <fstream>
#include <iostream>
std::map<std::string,std::vector<uint8_t>> Preferences::blobs;
std::map<std::string,String> Preferences::strings;
bool Preferences::failWrite=false;
bool WebServer::listening=false;
std::vector<MockRequest> WebServer::requests;
std::vector<MockResponse> WebServer::responses;
String WebServer::csrf;
bool DNSServer::active=false;
static int toneCalls=0,apiCalls=0;
bool mockTone(uint8_t volume){
  assert(WiFi.state==WIFI_AP && WebServer::listening && volume==80);
  assert(Provision::prefs.volume==90); // unsaved slider must not modify profile
  toneCalls++;return true;
}
String mockApi(){
  assert(WiFi.state==WIFI_STA && !WebServer::listening && !DNSServer::active);
  assert(Provision::prefs.volume==82 && !strcmp(Provision::prefs.voice,"marin"));
  apiCalls++;return "PASS: mock Realtime session accepted.";
}
int main(int argc,char **argv){
  using namespace Provision;
  assert(validVoiceSettings(defaultVoiceSettings()));
  assert(defaultVoiceSettings().volume==75);
  unsigned n=0;
  assert(parseBoundedUInt("0",1,0,100,n)&&n==0);
  assert(parseBoundedUInt("100",3,0,100,n)&&n==100);
  assert(!parseBoundedUInt("101",3,0,100,n));
  assert(!parseBoundedUInt("-1",2,0,100,n));
  assert(!parseBoundedUInt("7x",2,0,100,n));
  assert(!parseBoundedUInt(" 75",3,0,100,n));
  assert(!parseBoundedUInt("",0,0,100,n));
  assert(!parseBoundedUInt("0",1,1,4,n));
  assert(responseBytes(0)==576000&&responseBytes(1)==864000&&responseBytes(2)==1152000);
  assert(responseTokens(1)==400&&responseWords(1)==35);
  for(auto voice:VOICE_CHOICES)assert(isSupportedVoice(voice));
  assert(!isSupportedVoice("unknown"));
  Credentials old={};
  old.version=CREDENTIAL_VERSION;strcpy(old.ssid,"My & Home <Wifi>");strcpy(old.password,"private-wifi-pass");strcpy(old.apiKey,"sk-test-placeholder-not-a-real-key");
  Preferences db;db.putBytes("settings",&old,sizeof(old));db.putString("ap_pass","0123456789abcdef");
  assert(load() && configured && prefs.volume==75 && !strcmp(settings.apiKey,old.apiKey));
  assert(Preferences::blobs.count("profile3"));
  assert(Preferences::blobs.count("settings"));
  assert(setupPassword=="0123456789abcdef");
  // Upgrade intact v2.4 version-1 profile (same layout, model byte reserved=0).
  DeviceProfile oldProfile={};oldProfile.version=1;oldProfile.credentials=old;oldProfile.preferences=defaultVoiceSettings();oldProfile.preferences.volume=81;
  db.putBytes("profile2",&oldProfile,sizeof(oldProfile));Preferences::blobs.erase("profile3");
  assert(load()&&prefs.volume==81&&prefs.modelChoice==0&&Preferences::blobs.count("profile3")&&Preferences::blobs.count("profile2"));
  // Read and validate form data from the actual firmware handler.
  WebServer server(80);
  server.args={{"ssid",old.ssid},{"password",""},{"api",""},{"assistant_name","My <AI> \"Buddy\""},{"voice","cedar"},{"volume","90"},{"mic_gain","3"},{"response_length","2"},{"model","1"}};
  Credentials candidate={};VoiceSettings next={};
  assert(parseProfile(server,candidate,next)==nullptr);
  assert(next.modelChoice==1&&!strcmp(selectedModel(next),"gpt-realtime-1.5"));
  assert(next.volume==90&&next.micGain==3&&next.responseLength==2&&!strcmp(next.voice,"cedar"));
  assert(!strcmp(candidate.apiKey,old.apiKey)&&!strcmp(candidate.password,old.password));
  assert(store(candidate,next)&&load()&&prefs.volume==90&&prefs.responseLength==2);
  String html=page("csrf-example","nonce-example","PASS <example>");
  std::string doc=html.c_str();
  assert(doc.find("My &lt;AI&gt; &quot;Buddy&quot;")!=std::string::npos);
  assert(doc.find("PASS &lt;example&gt;")!=std::string::npos);
  assert(doc.find("My &amp; Home &lt;Wifi&gt;")!=std::string::npos);
  assert(doc.find("private-wifi-pass")==std::string::npos);
  assert(doc.find("sk-test-placeholder-not-a-real-key")==std::string::npos);
  assert(doc.find("value=\"cedar\" selected")!=std::string::npos);
  assert(doc.find("formaction=\"/api-test\"")!=std::string::npos);
  assert(doc.find("fetch('/speaker'")!=std::string::npos);
  secureHeaders(server,"nonce-example");
  assert(std::string(server.headers["Content-Security-Policy"].c_str()).find("script-src 'nonce-nonce-example'")!=std::string::npos);
  server.args["volume"]="101";assert(parseProfile(server,candidate,next)!=nullptr);server.args["volume"]="75";
  server.args["voice"]="fable";assert(parseProfile(server,candidate,next)!=nullptr);server.args["voice"]="marin";
  server.args["model"]="4";assert(parseProfile(server,candidate,next)!=nullptr);server.args["model"]="0";
  server.args["assistant_name"]=" ";assert(parseProfile(server,candidate,next)!=nullptr);
  server.args["assistant_name"]="PocketGPT";assert(parseProfile(server,candidate,next)==nullptr);
  // Failed store must not alter active settings; corrupt new profile must not roll back silently.
  Preferences::failWrite=true;assert(!store(candidate,next)&&prefs.volume==90);Preferences::failWrite=false;
  // End-to-end mocked setup route calls: CSRF failure, unsaved tone,
  // save-and-test with no LAN listener, restore AP and show result, save/restart.
  std::map<std::string,String> saved={{"csrf","$TOKEN"},{"ssid",old.ssid},{"password",""},{"api",""},{"assistant_name","PocketGPT"},{"voice","marin"},{"volume","82"},{"mic_gain","2"},{"response_length","1"},{"model","0"}};
  WebServer::requests={{HTTP_GET,"/",{}},{HTTP_POST,"/speaker",{{"csrf","bad"},{"volume","80"}}},
    {HTTP_POST,"/speaker",{{"csrf","$TOKEN"},{"volume","80"}}},{HTTP_POST,"/api-test",saved},{HTTP_GET,"/",{}},{HTTP_POST,"/save",saved}};
  runPortal(mockTone,mockApi);
  assert(toneCalls==1&&apiCalls==1&&!WebServer::listening&&!DNSServer::active&&WiFi.state==WIFI_OFF);
  assert(WebServer::responses.size()==6&&WebServer::responses[1].code==403&&WebServer::responses[2].code==200);
  assert(std::string(WebServer::responses[4].body.c_str()).find("PASS: mock Realtime session accepted.")!=std::string::npos);
  assert(prefs.volume==82);
  Preferences::blobs["profile3"]={0};assert(load()&&!configured&&prefs.volume==75);
  if(argc>1){std::ofstream out(argv[1]);out<<doc;}
  std::cout<<"Profile migration, settings, form bounds, secret non-disclosure, CSRF, speaker route, isolated API-test transition, and corruption tests passed.\n";
}
