#include "../PocketGPT/lan_dashboard.h"
#include <assert.h>
#include <iostream>
#include <fstream>
std::map<std::string,std::vector<uint8_t>> Preferences::blobs;
std::map<std::string,String> Preferences::strings;
bool Preferences::failWrite=false;
bool WebServer::listening=false;
std::vector<MockRequest> WebServer::requests;
std::vector<MockResponse> WebServer::responses;
String WebServer::csrf;
bool DNSServer::active=false;

int tones=0,apiAttempts=0,changes=0;
static bool tone(uint8_t volume){assert(volume==88&&Provision::prefs.volume==92);++tones;return true;}
static String api(){assert(WiFi.getMode()==WIFI_STA&&Dashboard::active);++apiAttempts;return "PASS: test session";}
static void change(){++changes;}
void tick(){Dashboard::service(true,tone,api,change);}
void submit(int method,const char *path,std::map<std::string,String> fields,int expected){
  WebServer::requests.push_back({method,path,fields});
  tick();assert(WebServer::responses.back().code==expected);
}
int main(int argc,char **argv){
  using namespace Provision;
  MicPrivacy::load();assert(!MicPrivacy::muted);
  assert(load()&&!configured&&validAdminPassword(lanPassword)&&lanPassword.length()==24&&lanPassword!=setupPassword);
  String password=lanPassword;
  assert(load()&&lanPassword==password);
  Credentials c={};c.version=CREDENTIAL_VERSION;strcpy(c.ssid,"HomeWiFi");strcpy(c.password,"test-wifi-secret");strcpy(c.apiKey,"sk-test-inactive-secret");
  assert(store(c,defaultVoiceSettings()));
  WiFi.mode(WIFI_STA);tick();
  assert(Dashboard::active&&WebServer::listening&&MDNS.active&&MDNS.service);
  auto &s=Dashboard::server;
  s.host="evil.example";
  submit(HTTP_GET,"/",{},403);
  s.host="192.168.1.42:80";
  s.peer.ip=IPAddress(192,168,2,8);
  submit(HTTP_GET,"/",{},403);
  s.peer.ip=IPAddress(192,168,1,77);
  submit(HTTP_GET,"/",{},401);
  s.auth="Basic xxx";s.authentic=true;
  submit(HTTP_GET,"/",{},401);
  s.auth="Digest placeholder";s.authentic=false;
  submit(HTTP_GET,"/",{},401);
  s.authentic=true;
  s.host="pocketgpt.local";
  submit(HTTP_GET,"/",{},200);
  std::string html=s.body.c_str();
  for(const char *hidden:{(const char*)c.password,(const char*)c.apiKey,password.c_str(),setupPassword.c_str()})
    assert(html.find(hidden)==std::string::npos);
  assert(html.find("75%")!=std::string::npos&&html.find("fetch('/status'")!=std::string::npos);
  if(argc>1){std::ofstream f(argv[1]);f<<html;}
  assert(std::string(page("csrf","nonce","").c_str()).find(password.c_str())!=std::string::npos);
  submit(HTTP_GET,"/status",{},200);
  assert(std::string(s.body.c_str()).find("192.168.1.42")!=std::string::npos);
  submit(HTTP_POST,"/speaker",{{"volume","88"},{"csrf","invalid"}},403);
  assert(tones==0);
  std::map<std::string,String> voice={{"csrf",Dashboard::csrf},{"volume","92"},{"mic_gain","3"},{"voice","cedar"},{"response_length","2"},{"model","1"},{"assistant_name","Pravin's <AI>"}};
  auto injected=voice;injected["api"]="sk-other-invalid";
  submit(HTTP_POST,"/save",injected,400);
  assert(prefs.volume==75);
  auto invalid=voice;invalid["volume"]="101";
  submit(HTTP_POST,"/save",invalid,400);
  Preferences::failWrite=true;submit(HTTP_POST,"/save",voice,500);Preferences::failWrite=false;
  assert(prefs.volume==75&&changes==0);
  submit(HTTP_POST,"/save",voice,303);
  assert(prefs.volume==92&&changes==1&&strcmp(settings.apiKey,c.apiKey)==0&&strcmp(settings.password,c.password)==0);
  assert(load()&&prefs.volume==92&&prefs.modelChoice==1&&!strcmp(selectedModel(prefs),"gpt-realtime-1.5")&&prefs.micGain==3&&!strcmp(prefs.voice,"cedar"));
  submit(HTTP_POST,"/speaker",{{"csrf",Dashboard::csrf},{"volume","88"}},200);
  assert(tones==1&&prefs.volume==92);
  submit(HTTP_POST,"/api-test",{{"csrf",Dashboard::csrf}},303);
  assert(Dashboard::actionPending()&&apiAttempts==0);
  submit(HTTP_POST,"/restart",{{"csrf",Dashboard::csrf}},409);
  delay(1300);tick();
  assert(!Dashboard::actionPending()&&apiAttempts==1&&Dashboard::report=="PASS: test session");
  submit(HTTP_GET,"/status",{},200);
  assert(std::string(s.body.c_str()).find("gpt-realtime-1.5")!=std::string::npos);
  assert(std::string(s.body.c_str()).find("PASS: test session")!=std::string::npos);
  submit(HTTP_POST,"/api-test",{{"csrf",Dashboard::csrf}},303);
  WiFi.connected=false;tick();assert(!Dashboard::active&&!WebServer::listening&&!MDNS.active);
  WiFi.connected=true;tick();assert(Dashboard::active&&!Dashboard::actionPending());
  String previousToken=Dashboard::csrf;
  WiFi.ip=IPAddress(192,168,1,43);tick();assert(Dashboard::active&&Dashboard::csrf!=previousToken);
  s.host="192.168.1.42";submit(HTTP_GET,"/",{},403);
  s.host="192.168.1.43";submit(HTTP_POST,"/restart",{{"csrf",previousToken}},403);
  WiFi.mode(WIFI_AP);tick();assert(!Dashboard::active&&!WebServer::listening);
  WiFi.mode(WIFI_STA);tick();assert(Dashboard::active);
  submit(HTTP_POST,"/restart",{{"csrf",Dashboard::csrf}},200);
  delay(1300);tick();assert(ESP.restarts==1&&!Dashboard::active&&!MDNS.active);
  // Wake enrollment: authenticated POST, template storage isolated from settings.
  tick();s.host="192.168.1.43";
  submit(HTTP_POST,"/wake-enroll",{{"csrf","bad"}},403);
  submit(HTTP_POST,"/wake-config",{{"csrf",Dashboard::csrf},{"enabled","1"},{"sensitivity","1"}},409);
  submit(HTTP_POST,"/wake-enroll",{{"csrf",Dashboard::csrf}},303);
  assert(Wake::enrolling&&!Wake::model.enabled);
  WakeCore::Phrase p={};p.length=32;
  for(unsigned i=0;i<p.length;i++)for(unsigned j=0;j<WakeCore::DIM;j++)p.frames[i].c[j]=(int8_t)(i+j);
  Wake::add(p);Wake::add(p);Wake::add(p);
  assert(!Wake::enrolling&&Wake::model.count==3&&!Wake::model.enabled);
  submit(HTTP_POST,"/wake-test",{{"csrf","bad"}},403);
  int previousAPI=apiAttempts;
  submit(HTTP_POST,"/wake-test",{{"csrf",Dashboard::csrf}},303);
  assert(Wake::testActive&&!Wake::model.enabled&&Wake::wantsMic());
  Wake::diag.blocks=18;Wake::diag.hasScore=true;Wake::diag.last.score=10.5f;Wake::diag.last.threshold=12.f;
  submit(HTTP_GET,"/status",{},200);
  std::string wakeStatus=s.body.c_str();
  assert(wakeStatus.find("LOCAL TEST")!=std::string::npos&&wakeStatus.find("microphone frames: 18")!=std::string::npos&&wakeStatus.find("10.5 / limit 12.0")!=std::string::npos);
  assert(apiAttempts==previousAPI);
  delay(60001);Wake::checkTimeout();assert(!Wake::testActive&&!Wake::wantsMic());
    submit(HTTP_POST,"/wake-config",{{"csrf",Dashboard::csrf},{"enabled","1"},{"sensitivity","0"}},303);
  Wake::load();assert(Wake::model.enabled&&Wake::model.count==3&&Wake::model.sensitivity==0);
  submit(HTTP_POST,"/wake-test",{{"csrf",Dashboard::csrf}},303);assert(Wake::testActive);
  submit(HTTP_POST,"/wake-test-stop",{{"csrf",Dashboard::csrf}},303);assert(!Wake::testActive&&Wake::wantsMic()&&Wake::model.enabled);
  submit(HTTP_POST,"/wake-enroll",{{"csrf",Dashboard::csrf}},303);
  delay(120001);Wake::checkTimeout();assert(!Wake::enrolling&&Wake::model.enabled);
  auto setMic=[&](const char *v,int code){
    submit(HTTP_POST,"/microphone",{{"csrf",Dashboard::csrf},{"muted",v},{"ajax","1"}},code);
  };
  const auto savedWake=Preferences::blobs.at("wake6");
  int attempts=apiAttempts;
  submit(HTTP_GET,"/microphone",{},404);
  submit(HTTP_POST,"/microphone",{{"csrf","bad"},{"muted","1"}},403);
  s.authentic=false;setMic("1",401);s.authentic=true;
  setMic("yes",400);setMic("",400);assert(!MicPrivacy::muted);
  submit(HTTP_POST,"/wake-test",{{"csrf",Dashboard::csrf}},303);
  assert(Wake::testActive&&Wake::wantsMic());
  setMic("1",200);
  assert(MicPrivacy::muted&&MicPrivacy::saved&&!Wake::testActive&&!Wake::wantsMic());
  assert(MicPrivacy::blocked(false)&&MicPrivacy::blocked(true));
  assert(s.headers["X-Mic-State"]=="muted");
  int changeCount=changes;setMic("1",200);assert(changes==changeCount);
  submit(HTTP_GET,"/",{},200);
  auto off=std::string(s.body.c_str());
  if(argc>2){std::ofstream f(argv[2]); f<<off;}
  assert(off.find("Unmute mic")!=std::string::npos&&off.find("Solid red LED")!=std::string::npos);
  assert(off.find("Ready when green")==std::string::npos);
  submit(HTTP_POST,"/wake-test",{{"csrf",Dashboard::csrf}},409);
  submit(HTTP_POST,"/wake-enroll",{{"csrf",Dashboard::csrf}},409);
  assert(!Wake::testActive&&!Wake::enrolling);
  submit(HTTP_POST,"/speaker",{{"csrf",Dashboard::csrf},{"volume","88"}},200);
  assert(tones==2&&prefs.volume==92&&MicPrivacy::muted);
  MicPrivacy::muted=false;MicPrivacy::load();Wake::load();
  assert(MicPrivacy::muted&&MicPrivacy::saved&&!Wake::wantsMic());
  Preferences::failWrite=true;setMic("0",500);
  assert(MicPrivacy::muted&&MicPrivacy::saved&&!Wake::wantsMic());
  Preferences::failWrite=false;setMic("0",200);
  assert(!MicPrivacy::muted&&Wake::wantsMic()&&MicPrivacy::blocked(true)&&!MicPrivacy::blocked(false));
  assert(!MicPrivacy::blocked(true));
  MicPrivacy::load();assert(!MicPrivacy::muted&&MicPrivacy::saved);
  submit(HTTP_POST,"/wake-enroll",{{"csrf",Dashboard::csrf}},303);
  assert(Wake::enrolling);
  Preferences::failWrite=true;setMic("1",500);Preferences::failWrite=false;
  assert(MicPrivacy::muted&&!MicPrivacy::saved&&s.headers["X-Mic-State"]=="temporary"&&!Wake::enrolling);
  setMic("1",200);assert(MicPrivacy::muted&&MicPrivacy::saved);
  Preferences::blobs["micMute"]={0x13};MicPrivacy::load();
  assert(MicPrivacy::muted&&!MicPrivacy::saved);
  submit(HTTP_POST,"/microphone",{{"csrf",Dashboard::csrf},{"muted","0"}},303);
  assert(!MicPrivacy::muted&&Wake::wantsMic()&&Wake::model.sensitivity==0);
  assert(Preferences::blobs.at("wake6")==savedWake&&apiAttempts==attempts);
  std::cout<<"Microphone persistence, failed writes, held button, authorization, local tests, enrollment and wake settings passed.\n";
  submit(HTTP_POST,"/wake-clear",{{"csrf",Dashboard::csrf}},303);
  Wake::load();assert(!Wake::model.enabled&&Wake::model.count==0);
  assert(settings.apiKey[0]&&prefs.volume==92);
  Preferences::strings.erase("lan_pass");Preferences::failWrite=true;
  assert(load()&&configured&&lanPassword.length()==0);
  tick();assert(!Dashboard::active);
  std::cout<<"LAN dashboard mocked routing: authentication, subnet/Host, CSRF, credential isolation, validation, persistence, queued API test/restart, local-only wake-test routes and diagnostics, disconnect/IP change/AP isolation passed.\n";
}
