#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace ssbt {
constexpr size_t MaxPeers=10;
struct Peer { uint8_t addr[6]; char name[64]; };
inline bool same(const uint8_t* a,const uint8_t* b){return memcmp(a,b,6)==0;}
inline bool validAddress(const uint8_t* a){const uint8_t zero[6]={};return !same(a,zero);}
struct Catalog {
  uint8_t count=0;
  Peer peers[MaxPeers]={};
  int find(const uint8_t* addr) const {for(unsigned i=0;i<count;++i)if(same(addr,peers[i].addr))return int(i);return -1;}
  bool valid() const {
    if(count>MaxPeers)return false;
    for(unsigned i=0;i<count;++i){if(!validAddress(peers[i].addr)||!memchr(peers[i].name,0,sizeof(peers[i].name)))return false;
      for(unsigned j=0;j<i;++j)if(same(peers[i].addr,peers[j].addr))return false;}
    return true;
  }
  bool canAdd(const uint8_t* addr) const {return validAddress(addr)&&(find(addr)>=0||count<MaxPeers);}
  bool upsert(const uint8_t* addr,const char* name){
    if(!canAdd(addr))return false;
    int i=find(addr);if(i<0)i=count++;
    memcpy(peers[i].addr,addr,6);
    if(name&&*name){size_t n=0;while(n<sizeof(peers[i].name)-1&&name[n])++n;memmove(peers[i].name,name,n);peers[i].name[n]=0;}
    return true;
  }
  bool erase(const uint8_t* addr){int i=find(addr);if(i<0)return false;for(unsigned j=i+1;j<count;++j)peers[j-1]=peers[j];peers[--count]=Peer{};return true;}
};
// Startup policy is independent of the previous session's manual-disconnect pause.
// A manual action in the current session still takes priority over startup.
enum class StartupAction { Idle, Reconnect, Discover };
inline StartupAction startupAction(bool stopped,bool paused,bool sleeping,bool autoReconnect,bool hasPreferred,bool wokeFromSleep,bool reconnectOnWake,bool scanOnBoot){
  if(stopped||paused||sleeping)return StartupAction::Idle;
  if(hasPreferred)return autoReconnect&&(!wokeFromSleep||reconnectOnWake)?StartupAction::Reconnect:StartupAction::Idle;
  return scanOnBoot?StartupAction::Discover:StartupAction::Idle;
}
inline bool retryAllowed(bool stopped,bool paused,bool sleeping,bool autoReconnect,bool hasPreferred,bool targetIsPreferred,int attempts,int limit){
  return !stopped&&!paused&&!sleeping&&autoReconnect&&hasPreferred&&targetIsPreferred&&(!limit||attempts<limit);
}
// Terminal events for the active teardown remain relevant after authorization is revoked.
inline bool terminalForTarget(const uint8_t* event,const uint8_t* target,bool active){return active&&same(event,target);}
}
