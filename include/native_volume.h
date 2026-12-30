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
// Coalesce quick edits, but bound latency during a continuous burst.
constexpr uint32_t QuietMs=120, MaxBurstMs=350, MinCommandMs=180;
// Single in-flight command. IDF 4.4.7 responses have no transaction label.
// After a timeout, never reuse this session for native commands.
struct Session {
 Active active=Local; bool blocked=false, pending=false; int confirmed=-1, sent=-1, sentPct=-1; uint32_t since=0;
 bool queued=false; int desired=-1; uint32_t editAt=0,burstAt=0;
 void begin(uint32_t now,int method,bool available){*this=Session();since=now;if(method!=Software&&available)active=Waiting;}
 void fallback(){active=Local;blocked=true;pending=false;confirmed=-1;queued=false;}
 bool expired(uint32_t now)const{return (active==Waiting&&!pending&&now-since>=3000)||(pending&&now-since>=1500);}
 bool wants(int pct)const{return !pending&&!blocked&&(active==Waiting||(active==Remote&&sentPct!=pct));}
 bool ready(int pct,uint32_t now){
   pct=clampPct(pct);
   if(active==Waiting)return wants(pct); // first negotiation is never delayed
   if(active!=Remote||blocked){queued=false;return false;}
   if(pct==sentPct){queued=false;desired=pct;return false;}
   if(!queued){queued=true;burstAt=now;desired=pct;editAt=now;}
   else if(desired!=pct){desired=pct;editAt=now;}
   if(pending)return false;
   if(pct==0)return true; // zero must not wait for the batching timer
   return now-since>=MinCommandMs && (now-editAt>=QuietMs || now-burstAt>=MaxBurstMs);
 }
 bool acceptNotification(int value,int requested){return !wants(requested)&&notify(value);}
 void request(int pct,uint32_t now){queued=false;desired=pct;pending=true;sentPct=pct;sent=toWire(pct);since=now;}
 bool ack(int value){if(!pending||blocked||value<0||value>127)return false;pending=false;
   // Do not enable unity playback if zero was refused or a large upward mismatch occurs.
   if((sent==0&&value!=0)||value>sent+8){fallback();return false;}
   confirmed=value;active=Remote;return true;}
 bool notify(int value){if(active!=Remote||blocked||pending||value<0||value>127||value==confirmed)return false;confirmed=value;sentPct=fromWire(value);return true;}
 // Initial negotiation remains silent. During normal native adjustments,
 // temporarily attenuate (never boost) instead of cutting the PCM stream.
 // The remote gain curve is unknown: this ratio is an engineering guard,
 // not a calibrated prediction of earbud SPL. Restore unity after ACK.
 int target(int pct)const{
   pct=clampPct(pct);
   if(active==Waiting)return -1;
   if(active!=Remote)return pct;
   if(!pct)return 0;
   if(pending||sentPct!=pct){
     int high=confirmed;
     if(pending&&sent>high)high=sent;
     const int requested=toWire(pct);
     if(high>requested){const int scale=100*requested/high;return scale>0?scale:1;}
   }
   return 100;
 }
 int alertTarget(int pct)const{const int t=target(pct);return t<=0?0:(active==Remote?t:100);}
};
}
