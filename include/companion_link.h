#pragma once
#include "companion_session.h"
namespace ssapi {
// Main-task link ownership. Only a verified transport may supply approval and
// encryption evidence. A handle alone is never authorization.
struct Link {
  Session session;
  uint32_t handle=0, generation=0, closingAt=0;
  bool closing=false, poisoned=false;
  bool open(uint32_t h,bool approved,bool encrypted){
    if(!h||closing||poisoned||session.attached)return false;
    uint32_t g=generation+1;if(!g)g=1;
    if(!session.open(g,approved,encrypted))return false;
    generation=g;handle=h;return true;
  }
  bool matches(uint32_t h,uint32_t g) const {return session.attached&&h==handle&&g==generation;}
  bool receive(uint32_t h,uint32_t g,const uint8_t* p,size_t n){return matches(h,g)&&!closing&&session.receive(g,p,n);}
  void written(uint32_t h,uint32_t g,bool ok,size_t n,bool cong){if(matches(h,g))session.written(g,ok,n,cong);}
  void congestion(uint32_t h,uint32_t g,bool value){if(matches(h,g))session.congestion(g,value);}
  void closed(uint32_t h,uint32_t g){if(matches(h,g)){session.closed(g);handle=0;closing=false;}}
  template<class Disconnect> void close(uint32_t now,const char* why,Disconnect disconnect){
    if(!session.attached||closing)return;
    session.stop(why);closing=true;closingAt=now;
    if(!disconnect(handle))poisoned=true; // never recycle storage until close
  }
  template<class Apply,class Write,class Disconnect> void pump(uint32_t now,bool authorized,const char* token,
      sscontrol::Backend& backend,Apply apply,Write write,Disconnect disconnect){
    if(closing){if(uint32_t(now-closingAt)>=5000)poisoned=true;return;}
    if(!session.attached)return;
    session.pump(now,authorized,token,backend,apply,[&](const uint8_t* p,size_t n){return write(handle,p,n);});
    if(session.fault)close(now,session.reason,disconnect);
  }
};
}
