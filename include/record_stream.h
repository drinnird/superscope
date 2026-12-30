#pragma once
// Transport-independent raw PCM recording. Caller serializes access to Queue.
// No storage, heap allocation, or waiting for I/O on the producer path.
#include "companion_frame.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
namespace ssrec {
constexpr uint32_t Rate=44100, MaxSeconds=30;
constexpr size_t BlockSamples=256, Slots=8, AudioMeta=12, EndBytes=28;
constexpr size_t MaxFrame=ss::HEADER+AudioMeta+2*BlockSamples;
enum Reason:uint8_t { User=1, Limit=2, Power=3, CaptureFault=4, SourceUnavailable=5 };
inline void put32(uint8_t* p,uint32_t x){for(unsigned i=0;i<4;++i)p[i]=uint8_t(x>>(8*i));}
inline void put64(uint8_t* p,uint64_t x){for(unsigned i=0;i<8;++i)p[i]=uint8_t(x>>(8*i));}
inline uint32_t get32(const uint8_t* p){uint32_t x=0;for(unsigned i=0;i<4;++i)x|=uint32_t(p[i])<<(8*i);return x;}
inline uint64_t get64(const uint8_t* p){uint64_t x=0;for(unsigned i=0;i<8;++i)x|=uint64_t(p[i])<<(8*i);return x;}
struct Block {uint64_t first=0;uint16_t count=0;int16_t samples[BlockSamples]{};};
struct EndInfo {uint32_t session=0;uint64_t total=0,dropped=0;uint32_t faults=0;Reason reason=User;};
class Queue {
  Block blocks[Slots];size_t head=0,used=0;bool capturing=false, pending=false;
  EndInfo summary{};
public:
  bool start(uint32_t session){if(!session||capturing||pending)return false;head=used=0;summary=EndInfo{};summary.session=session;capturing=pending=true;return true;}
  bool active()const{return capturing;} bool busy()const{return pending;}
  void stop(Reason r){if(capturing){capturing=false;summary.reason=r;}}
  void fault(){if(capturing){++summary.faults;stop(CaptureFault);}}
  bool push(const int16_t* p,size_t n){
    if(!capturing)return false;
    if(!p||!n||n>BlockSamples){fault();return false;}
    const uint64_t remaining=uint64_t(Rate)*MaxSeconds-summary.total;
    if(n>remaining)n=size_t(remaining);
    bool accepted=false;
    if(n){if(used<Slots){Block& b=blocks[(head+used)%Slots];b.first=summary.total;b.count=uint16_t(n);std::memcpy(b.samples,p,n*sizeof(int16_t));++used;accepted=true;}
      else summary.dropped+=n;
      summary.total+=n;
    }
    if(summary.total==uint64_t(Rate)*MaxSeconds)stop(Limit);
    return accepted;
  }
  bool pop(Block& b){if(!used)return false;b=blocks[head];head=(head+1)%Slots;--used;return true;}
  bool finish(EndInfo& e){if(!pending||capturing||used)return false;e=summary;pending=false;return true;}
  void abandon(){capturing=pending=false;head=used=0;}
};
inline size_t audioFrame(uint8_t* dst,size_t cap,uint32_t seq,uint32_t session,const Block& b){
  if(!session||!seq||!b.count||b.count>BlockSamples||b.first>uint64_t(Rate)*MaxSeconds-b.count)return 0;
  uint8_t p[AudioMeta+2*BlockSamples];put32(p,session);put64(p+4,b.first);
  for(size_t i=0;i<b.count;++i){uint16_t v=uint16_t(b.samples[i]);p[12+2*i]=uint8_t(v);p[13+2*i]=uint8_t(v>>8);}
  return ss::encode(dst,cap,ss::Audio,seq,p,AudioMeta+2*b.count);
}
inline size_t endFrame(uint8_t* dst,size_t cap,uint32_t seq,const EndInfo& e){
  if(!seq||!e.session||e.total>uint64_t(Rate)*MaxSeconds||e.dropped>e.total||e.reason<User||e.reason>SourceUnavailable)return 0;
  uint8_t p[EndBytes]{};put32(p,e.session);put64(p+4,e.total);put64(p+12,e.dropped);put32(p+20,e.faults);p[24]=e.reason;
  return ss::encode(dst,cap,ss::End,seq,p,sizeof p);
}
inline size_t startFrame(uint8_t* dst,size_t cap,uint32_t session){
  if(!session)return 0;
  char p[160];int n=std::snprintf(p,sizeof p,"{\"recording\":true,\"session\":%lu,\"source\":\"raw_mono\",\"rate\":44100,\"bits\":16,\"channels\":1,\"max_seconds\":30}",(unsigned long)session);
  if(n<0||size_t(n)>=sizeof p)return 0;
  return ss::encode(dst,cap,ss::Reply,1,reinterpret_cast<const uint8_t*>(p),size_t(n));
}
// USB adapter ONLY: wrap wire frame + CRC32 in a newline-delimited base64 line.
// SPP will use the unwrapped SS frames, no USB-specific encoding.
inline uint32_t crc32(const uint8_t* p,size_t n){uint32_t c=~0u;while(n--){c^=*p++;for(unsigned i=0;i<8;++i)c=(c>>1)^(0xedb88320u&uint32_t(-int(c&1)));}return ~c;}
constexpr size_t UsbLineCap=6+4*((MaxFrame+4+2)/3)+1;
inline size_t usbLine(char* out,size_t cap,const uint8_t* frame,size_t n){
  static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  if(!out||!frame||n<ss::HEADER||n>MaxFrame||cap<6+4*((n+4+2)/3)+1)return 0;
  uint8_t bytes[MaxFrame+4];std::memcpy(bytes,frame,n);put32(bytes+n,crc32(frame,n));n+=4;
  std::memcpy(out,"REC1: ",6);size_t pos=6;
  for(size_t i=0;i<n;i+=3){uint32_t x=uint32_t(bytes[i])<<16;if(i+1<n)x|=uint32_t(bytes[i+1])<<8;if(i+2<n)x|=bytes[i+2];
    out[pos++]=alphabet[x>>18];out[pos++]=alphabet[(x>>12)&63];out[pos++]=i+1<n?alphabet[(x>>6)&63]:'=';out[pos++]=i+2<n?alphabet[x&63]:'=';}
  out[pos++]='\n';return pos;
}
}
