#include "companion_frame.h"
#include <cassert>
#include <cstdio>
int main(){uint8_t buf[ss::HEADER+ss::MAX_PAYLOAD]; const uint8_t payload[]={1,2,3};
 size_t n=ss::encode(buf,sizeof(buf),ss::Control,42,payload,sizeof(payload));assert(n==13);
 ss::Decoder d;int calls=0;auto cb=[&](uint8_t type,uint32_t seq,const uint8_t* p,size_t len){assert(type==ss::Control&&seq==42&&len==3&&p[2]==3);++calls;};
 for(size_t i=0;i<n;i++){assert(d.feed(buf+i,1,cb));}assert(calls==1);
 assert(d.feed(buf,n,cb)&&calls==2);buf[0]=0;assert(!d.feed(buf,n,cb)&&d.failed);assert(!d.feed(buf,n,cb));
 assert(!ss::encode(buf,sizeof(buf),ss::Control,42,payload,ss::MAX_PAYLOAD+1));puts("PASS: framed control split input, repeated frames and malformed header");}
