#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace ss {
// Wire header: SS, version, type, uint32 sequence, uint16 length (LE).
constexpr size_t HEADER=10, MAX_PAYLOAD=2048;
enum Type:uint8_t { Control=1, Reply=2, State=3, Audio=4, End=5, Error=6 };
inline bool validType(uint8_t t){return t>=Control&&t<=Error;}
inline size_t encode(uint8_t* dst,size_t cap,uint8_t type,uint32_t seq,const uint8_t* p,size_t n){
 if(!dst||!validType(type)||n>MAX_PAYLOAD||cap<HEADER+n||(n&&!p))return 0;
 dst[0]='S';dst[1]='S';dst[2]=1;dst[3]=type;
 for(unsigned i=0;i<4;i++)dst[4+i]=uint8_t(seq>>(8*i));
 dst[8]=uint8_t(n);dst[9]=uint8_t(n>>8);if(n)std::memcpy(dst+HEADER,p,n);return HEADER+n;
}
// One bounded frame at a time; close connection on malformed header.
struct Decoder {
 uint8_t buf[HEADER+MAX_PAYLOAD]{}; size_t used=0, need=HEADER; bool failed=false;
 template<class Handler> bool feed(const uint8_t* data,size_t n,Handler onFrame){
  if(failed||(!data&&n))return false;
  for(size_t i=0;i<n;i++){
   buf[used++]=data[i];
   if(used==HEADER){
    size_t len=size_t(buf[8])|(size_t(buf[9])<<8);
    if(buf[0]!='S'||buf[1]!='S'||buf[2]!=1||!validType(buf[3])||len>MAX_PAYLOAD){failed=true;return false;}
    need=HEADER+len;
   }
   if(used==need){uint32_t seq=0;for(unsigned j=0;j<4;j++)seq|=uint32_t(buf[4+j])<<(8*j);onFrame(buf[3],seq,buf+HEADER,need-HEADER);used=0;need=HEADER;}
  }return true;
 }
};
}
