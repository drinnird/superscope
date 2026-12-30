#pragma once
#include "companion_endpoint.h"
namespace ssapi {
// Main-task-only transport session. SDK adapter must copy callback data into a
// bounded event queue and attach a connection generation, never call this there.
// Authorization is external: only verified encrypted, locally approved links.
struct Session {
  static constexpr size_t RX_CAP=4096;
  static constexpr uint32_t WRITE_TIMEOUT=5000;
  Endpoint endpoint; ss::Decoder decoder;
  uint8_t rx[RX_CAP]{}, tx[ss::HEADER+ss::MAX_PAYLOAD]{};
  size_t head=0, count=0, txSize=0;
  uint32_t generation=0, started=0, lastRev=0;
  bool attached=false, active=false, fault=false, congested=false, inFlight=false, haveState=false;
  bool congestionTiming=false, frameTiming=false; uint32_t congestionAt=0, frameAt=0;
  const char* reason="closed";
  void stop(const char* why){active=false;fault=true;reason=why;count=0;endpoint.reset();}
  // Do not reuse session storage until old SDK write/close has completed.
  bool open(uint32_t g,bool approved,bool encrypted){
    if(attached||inFlight||!g||g==generation||!approved||!encrypted)return false;
    generation=g;head=count=txSize=0;decoder=ss::Decoder{};endpoint.reset();
    attached=active=true;fault=congested=inFlight=haveState=congestionTiming=frameTiming=false;reason="active";return true;
  }
  bool receive(uint32_t g,const uint8_t* p,size_t n){
    if(!active||g!=generation)return false;
    if((!p&&n)||n>RX_CAP-count){stop("rx_overflow");return false;}
    for(size_t i=0;i<n;i++)rx[(head+count+i)%RX_CAP]=p[i];
    count+=n;return true;
  }
  void congestion(uint32_t g,bool value){if(active&&g==generation)congested=value;}
  void closed(uint32_t g){if(g==generation){stop("closed");attached=false;inFlight=false;txSize=0;}}
  void revoke(uint32_t g){if(g==generation)stop("revoked");}
  void written(uint32_t g,bool ok,size_t n,bool cong){
    if(g!=generation||!inFlight)return;
    inFlight=false;congested=cong;
    if(!ok||n!=txSize){stop("write_failed");return;}
    txSize=0;
  }
  // write() must only submit asynchronously; completion comes through written().
  // Bounded work per pump; one frame per pump, no dynamic allocation.
  template<class Apply,class Write> void pump(uint32_t now,bool authorized,const char* token,
      sscontrol::Backend& backend,Apply apply,Write write){
    if(!active)return;
    if(!authorized){stop("revoked");return;}
    if(inFlight){if(uint32_t(now-started)>=WRITE_TIMEOUT)stop("write_timeout");return;}
    if(congested){if(!congestionTiming){congestionTiming=true;congestionAt=now;}else if(uint32_t(now-congestionAt)>=WRITE_TIMEOUT)stop("congestion_timeout");return;}
    congestionTiming=false;
    if(frameTiming&&uint32_t(now-frameAt)>=WRITE_TIMEOUT){stop("frame_timeout");return;}
    Response response;bool ready=false;uint32_t seq=0;
    for(size_t i=0;i<512&&count&&!ready&&active;i++){
      uint8_t byte=rx[head];head=(head+1)%RX_CAP;--count;
      bool ok=decoder.feed(&byte,1,[&](uint8_t type,uint32_t id,const uint8_t* p,size_t n){
        if(type!=ss::Control||!id){stop("bad_client_frame");return;}
        seq=id;endpoint.dispatch(authorized,token,backend,p,n,apply,response);ready=true;
        // Only state responses contain the full snapshot. Track every revision
        // independently; a redundant state event is harmless and intentional.
      });
      if(!ok){stop("bad_frame");return;}
    }
    if(!active)return;
    if(decoder.used){if(!frameTiming){frameTiming=true;frameAt=now;}}else frameTiming=false;
    if(!ready&&!count&&decoder.used==0&&endpoint.greeted&&backend.initialized&&validToken(token)
        &&(!haveState||lastRev!=backend.rev)){
      Endpoint::state(response,backend,token);response.finish();
      if(response.type==ss::Error){stop("state_too_large");return;}
      response.type=ss::State;seq=0;ready=true;lastRev=backend.rev;haveState=true;
    }
    if(!ready)return;
    txSize=ss::encode(tx,sizeof tx,response.type,seq,reinterpret_cast<const uint8_t*>(response.data),response.size);
    if(!txSize){stop("encode_failed");return;}
    started=now;inFlight=true;
    if(!write(tx,txSize)){inFlight=false;stop("write_submit_failed");}
  }
};
} // namespace ssapi
