#include "bt_compat.h"
#include <cassert>
#include <cstdio>
using namespace ssbt;
int main(){
  assert(portableAudioClass(4,7));assert(!portableAudioClass(4,0));assert(!portableAudioClass(4,2));assert(!portableAudioClass(2,7));
  assert(audioSinkUuid(2,0x110B));assert(audioSinkUuid(4,0x110B));
  assert(!audioSinkUuid(2,0x110A));assert(!audioSinkUuid(4,0x110E));
  uint8_t uuid[16]={0,0,0x11,0x0B,0,0,0x10,0,0x80,0,0,0x80,0x5F,0x9B,0x34,0xFB},rev[16];
  for(int i=0;i<16;++i)rev[i]=uuid[15-i];
  assert(audioSinkUuid(16,0,uuid));assert(audioSinkUuid(16,0,rev));
  uuid[3]=0x0A;assert(!audioSinkUuid(16,0,uuid));assert(!audioSinkUuid(16,0));assert(!audioSinkUuid(3,0x110B));
  assert(comparisonAllowed(true,true,false,false,true,true,false,100,99));
  assert(!comparisonAllowed(false,true,false,false,true,true,false,100,99));
  assert(!comparisonAllowed(true,false,false,false,true,true,false,100,99));
  assert(!comparisonAllowed(true,true,true,false,true,true,false,100,99));
  assert(!comparisonAllowed(true,true,false,true,true,true,false,100,99));
  assert(!comparisonAllowed(true,true,false,false,false,true,false,100,99));
  assert(!comparisonAllowed(true,true,false,false,true,false,false,100,99));
  assert(!comparisonAllowed(true,true,false,false,true,true,true,100,99));
  assert(!comparisonAllowed(true,true,false,false,true,true,false,15099,99));
  assert(comparisonAllowed(true,true,false,false,true,true,false,10,UINT32_MAX-10));
  assert(lastBackRow(0,1)&&lastBackRow(1,2)&&lastBackRow(5,6));
  assert(!lastBackRow(-1,0)&&!lastBackRow(0,2)&&!lastBackRow(2,2));
  puts("PASS: Portable Audio class matching, SDP Audio Sink UUID decoding, SSP confirmation guards and Back row indexing");
}
