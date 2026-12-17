#include "../PocketGPT/credential_rules.h"
#include <assert.h>
#include <stdio.h>
int main(){
  assert(validSSID("Home WiFi",9));
  assert(!validSSID("",0));
  char ssid[34];memset(ssid,'a',33);ssid[33]=0;
  assert(!validSSID(ssid,33));ssid[32]=0;assert(validSSID(ssid,32));
  assert(!validSSID("abc\n",4));
  assert(validPassword("",0));assert(validPassword("password",8));
  assert(!validPassword("short",5));assert(!validPassword("pass\nword",9));
  char pass[65];memset(pass,'a',64);pass[64]=0;assert(!validPassword(pass,64));pass[63]=0;assert(validPassword(pass,63));
  const char *dummy="sk-test-not-a-real-credential";
  assert(validAPIKey(dummy,strlen(dummy)));assert(!validAPIKey("sk-short",8));
  const char *inject="sk-test-invalid\r\nAuthorization";
  assert(!validAPIKey(inject,strlen(inject)));
  assert(!validAPIKey("xx-test-not-a-real-credential",29));
  assert(!validAPIKey("sk-test-with a space-and-text",29));
  Credentials c={};c.version=CREDENTIAL_VERSION;strcpy(c.ssid,"Home WiFi");strcpy(c.password,"password");strcpy(c.apiKey,dummy);
  assert(validCredentials(c));
  c.version=0;assert(!validCredentials(c));c.version=CREDENTIAL_VERSION;
  memset(c.apiKey,'x',sizeof(c.apiKey));assert(!validCredentials(c));
  puts("All credential validation assertions passed");
}
