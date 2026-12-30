#pragma once
#include <stdint.h>
#include <cmath>
namespace ssvolume {
inline int clampPct(int p){return p<0?0:p>100?100:p;}
inline int toWire(int p){return (clampPct(p)*127+50)/100;}
inline int fromWire(int v){return (v*100+63)/127;}
inline float softwareScale(int p,int curve){p=clampPct(p);if(!p)return 0;return curve?powf(10.0f,(-40.0f*(100-p)/100)/20):p*.01f;}
enum Method { Auto=0, Native=1, Software=2 };
enum Active { Waiting, Local, Remote };
// Single in-flight command. IDF 4.4.7 responses have no transaction label.
// After a timeout, never reuse this session for native commands.
struct Session {
 Active active=Local; bool blocked=false, pending=false; int confirmed=-1, sent=-1, sentPct=-1; uint32_t since=0;
 void begin(uint32_t now,int method,bool available){*this=Session();since=now;if(method!=Software&&available)active=Waiting;}
 void fallback(){active=Local;blocked=true;pending=false;confirmed=-1;}
 bool expired(uint32_t now)const{return (active==Waiting&&!pending&&now-since>=3000)||(pending&&now-since>=1500);}
 bool wants(int pct)const{return !pending&&!blocked&&(active==Waiting||(active==Remote&&sentPct!=pct));}
 void request(int pct,uint32_t now){pending=true;sentPct=pct;sent=toWire(pct);since=now;}
 bool ack(int value){if(!pending||blocked||value<0||value>127)return false;pending=false;
   // Do not enable unity playback if zero was refused or a large upward mismatch occurs.
   if((sent==0&&value!=0)||value>sent+8){fallback();return false;}
   confirmed=value;active=Remote;return true;}
 bool notify(int value){if(active!=Remote||blocked||pending||value<0||value>127||value==confirmed)return false;confirmed=value;sentPct=fromWire(value);return true;}
 int target(int pct)const{return active==Waiting?-1:active==Remote?(pct==0?0:(((pending||sentPct!=pct)&&toWire(pct)<confirmed)?-1:100)):clampPct(pct);}
};
}
