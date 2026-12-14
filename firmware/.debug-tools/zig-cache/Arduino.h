#pragma once
// Interfaces for the temporary host display harness only.
#include <cstdio>
#include <ctime>
#include <cstring>
#include <string>
#include <cstdlib>
struct String : std::string {
    using std::string::string;
    String(const std::string &s) : std::string(s) {}
    void trim() { }
    long toInt() const { return std::atol(c_str()); }
    void toCharArray(char *dest,size_t n) const { snprintf(dest,n,"%s",c_str()); }
};
static uint32_t hostMillis=50000;
inline uint32_t millis() {return hostMillis;}
tm *localtime_r(const time_t *v, tm *out) {return localtime_s(out,v)==0 ? out : nullptr;}
struct { void println(const char*){} void printf(const char*, ...){} } Serial;
struct Preferences {
    size_t putBytes(const char*,const void*,size_t n){return n;}
    int putUChar(const char*,unsigned char){return 1;}
};
struct IPAddress { IPAddress(int,int,int,int){} };
struct WebServer { WebServer(IPAddress,int){} };
constexpr int WIFI_AUTH_OPEN=0, WIFI_SCAN_RUNNING=-1, WL_CONNECTED=1;
struct {
    void setAutoReconnect(bool){}
    void begin(const char*,const char*){}
    void disconnect(){}
    int status(){return WL_CONNECTED;}
    String SSID(int i=0){return i?"Studio":"Desk";}
    int scanComplete(){return 2;}
    int scanNetworks(bool){return -1;}
    int encryptionType(int){return 1;}
} WiFi;
void configTzTime(const char*,const char*,const char*){}
void analogWrite(int,int){}
int constrain(int n,int a,int b){return n<a?a:n>b?b:n;}
void strlcpy(char *a,const char *b,size_t n){snprintf(a,n,"%s",b);}
namespace board_clock {
bool validEpoch(time_t t){return t>1700000000;}
bool setUnixTime(time_t){return true;}
}
