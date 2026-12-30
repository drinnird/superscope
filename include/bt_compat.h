#pragma once
#include <stdint.h>
#include <string.h>
namespace ssbt {
// Bluetooth SIG Audio/Video major class and Portable Audio minor class.
constexpr unsigned PortableAudioMajor=4, PortableAudioMinor=7;
inline bool portableAudioClass(unsigned major,unsigned minor){return major==PortableAudioMajor&&minor==PortableAudioMinor;}
// Match the Bluetooth base UUID in both common byte orders. The SDK logs raw
// 128-bit bytes rather than assuming a display order.
inline bool audioSinkUuid(unsigned len,uint32_t shortUuid,const uint8_t* raw=nullptr){
  if(len==2||len==4)return shortUuid==0x110B;
  if(len!=16||!raw)return false;
  const uint8_t big[16]={0,0,0x11,0x0B,0,0,0x10,0,0x80,0,0,0x80,0x5F,0x9B,0x34,0xFB};
  if(!memcmp(raw,big,16))return true;
  for(unsigned i=0;i<16;++i)if(raw[i]!=big[15-i])return false;
  return true;
}
constexpr uint32_t CompareTimeoutMs=15000, SdpTimeoutMs=20000;
inline bool comparisonAllowed(bool pending,bool connecting,bool stopped,bool tearingDown,bool authorized,bool samePeer,bool sleeping,uint32_t now,uint32_t started){
  return pending&&connecting&&!stopped&&!tearingDown&&authorized&&samePeer&&!sleeping&&now-started<CompareTimeoutMs;
}
inline bool lastBackRow(int cursor,int count){return count>0&&cursor==count-1;}
}
