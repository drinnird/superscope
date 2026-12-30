#include "bt_peers.h"
#include <cassert>
#include <cstdio>
using namespace ssbt;
int main(){
  Catalog c;uint8_t a[6]={1},b[6]={2},z[6]={};
  assert(c.valid()&&!c.canAdd(z));
  assert(c.upsert(a,"Original")&&c.upsert(b,"Second"));
  assert(c.upsert(a,"Renamed")&&c.count==2&&c.find(a)==0);
  assert(strcmp(c.peers[0].name,"Renamed")==0);
  Catalog persisted;memcpy(&persisted,&c,sizeof(c));assert(persisted.valid()&&persisted.find(b)==1);
  assert(persisted.erase(a)&&persisted.count==1&&persisted.find(b)==0&&!persisted.erase(a));
  for(unsigned i=3;i<=11;++i){uint8_t x[6]={uint8_t(i)};assert(persisted.upsert(x,"name"));}
  assert(persisted.count==MaxPeers&&persisted.valid()&&!persisted.upsert(a,"No eviction"));
  assert(persisted.upsert(b,"Still update"));
  persisted.count=255;assert(!persisted.valid());
  Catalog invalid=c;memset(invalid.peers[0].name,'X',64);assert(!invalid.valid());
  invalid=c;invalid.peers[1]=invalid.peers[0];assert(!invalid.valid());
  using A=StartupAction;
  // Cold boot and deep-sleep wake are fresh sessions, irrespective of previous manual actions.
  assert(startupAction(false,false,false,true,true,false,false,true)==A::Reconnect);
  assert(startupAction(false,false,false,true,true,true,true,true)==A::Reconnect);
  assert(startupAction(false,false,false,true,true,true,false,true)==A::Idle);
  assert(startupAction(false,false,false,false,true,false,true,true)==A::Idle);
  assert(startupAction(false,false,false,false,true,true,true,true)==A::Idle);
  assert(startupAction(true,false,false,true,true,false,true,true)==A::Idle);
  assert(startupAction(false,true,false,true,true,true,true,true)==A::Idle);
  assert(startupAction(false,false,true,true,true,false,true,true)==A::Idle);
  assert(startupAction(false,false,false,true,false,false,true,true)==A::Discover);
  assert(startupAction(false,false,false,true,false,false,true,false)==A::Idle);
  assert(startupAction(true,true,false,true,false,false,true,true)==A::Idle);
  // Same-session manual pause suppresses retries; restart clears only volatile state.
  bool stopped=true, paused=true;
  assert(!retryAllowed(stopped,paused,false,true,true,true,0,0));
  stopped=paused=false;
  assert(startupAction(stopped,paused,false,true,true,true,true,true)==A::Reconnect);
  assert(retryAllowed(stopped,paused,false,true,true,true,0,0));
  assert(retryAllowed(false,false,false,true,true,true,1,3));
  assert(!retryAllowed(true,false,false,true,true,true,1,3));
  assert(!retryAllowed(false,true,false,true,true,true,1,3));
  assert(!retryAllowed(false,false,false,true,true,false,1,3));
  assert(!retryAllowed(false,false,false,true,true,true,3,3));
  assert(!retryAllowed(false,false,true,true,true,true,1,0));
  assert(!retryAllowed(false,false,false,false,true,true,1,0));
  assert(!retryAllowed(false,false,false,true,false,true,1,0));
  assert(retryAllowed(false,false,false,true,true,true,100,0));
  assert(terminalForTarget(a,a,true)&&!terminalForTarget(a,b,true)&&!terminalForTarget(a,a,false));
  puts("PASS: saved catalog, targeted erase, bounded capacity, startup, session pause, retry and terminal-event policy");
}
