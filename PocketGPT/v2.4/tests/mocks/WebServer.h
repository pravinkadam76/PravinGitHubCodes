#pragma once
#include "Arduino.h"
#include <map>
#include <string>
#include <vector>
#include <functional>
enum{HTTP_GET,HTTP_POST};
struct MockClient{void stop(){}};
struct MockRequest{
  int method;std::string path;std::map<std::string,String> fields;
};
struct MockResponse{int code;String body;};
class WebServer{
  std::map<std::pair<int,std::string>,std::function<void()>> handlers;
  std::function<void()> missing;
public:
  static bool listening;
  static std::vector<MockRequest> requests;
  static std::vector<MockResponse> responses;
  static String csrf;
  std::map<std::string,String> args,headers;
  String host="192.168.4.1",body;
  int code=0;
  explicit WebServer(int){}
  String hostHeader(){return host;}
  String arg(const char *n){return args[n];}
  void sendHeader(const char *n,const String &v,bool=false){headers[n]=v;}
  void send(int c,const char*,const String &b){code=c;body=b;}
  template<class T>void on(const char *path,int method,T t){handlers[{method,path}]=t;}
  template<class T>void onNotFound(T t){missing=t;}
  void begin(){listening=true;}
  void stop(){listening=false;}
  void handleClient(){
    if(!listening||requests.empty())return;
    auto r=requests.front();requests.erase(requests.begin());args=r.fields;
    if(args["csrf"]=="$TOKEN")args["csrf"]=csrf;
    auto it=handlers.find({r.method,r.path});if(it!=handlers.end())it->second();else if(missing)missing();
    responses.push_back({code,body});
    if(r.method==HTTP_GET&&r.path=="/"){
      std::string html=body.c_str(),marker="id=\"csrf\" value=\"";
      auto pos=html.find(marker);
      if(pos!=std::string::npos){pos+=marker.size();csrf=html.substr(pos,html.find('"',pos)-pos);}
    }
  }
  MockClient client(){return MockClient();}
};
