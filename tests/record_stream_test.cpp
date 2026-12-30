#include "record_stream.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace ssrec;
static void emit(FILE* f,const uint8_t* frame,size_t n){char line[UsbLineCap];size_t len=usbLine(line,sizeof line,frame,n);assert(len);if(f)assert(fwrite(line,1,len,f)==len);}
int main(int argc,char** argv){
 FILE* f=argc==2?fopen(argv[1],"wb"):nullptr;assert(argc!=2||f);
 Queue q;Block b;EndInfo e;int16_t samples[BlockSamples];for(unsigned i=0;i<BlockSamples;++i)samples[i]=int16_t(int(i)*200-25000);
 uint8_t frame[MaxFrame];assert(!q.start(0)&&q.start(42)&&!q.start(43));emit(f,frame,startFrame(frame,sizeof frame,42));
 for(unsigned i=0;i<Slots;++i)assert(q.push(samples,BlockSamples));
 assert(!q.push(samples,BlockSamples)); // a whole block is dropped, not time-compressed
 uint32_t seq=2;assert(q.pop(b)&&b.first==0);emit(f,frame,audioFrame(frame,sizeof frame,seq++,42,b));
 assert(q.push(samples,17)); // later block follows the gap
 q.stop(User);assert(!q.push(samples,1)&&!q.start(43));
 for(unsigned i=1;i<Slots;++i){assert(q.pop(b)&&b.first==i*BlockSamples);emit(f,frame,audioFrame(frame,sizeof frame,seq++,42,b));}
 assert(q.pop(b)&&b.first==(Slots+1)*BlockSamples&&b.count==17);emit(f,frame,audioFrame(frame,sizeof frame,seq++,42,b));
 assert(!q.pop(b)&&q.finish(e)&&e.total==(Slots+1)*BlockSamples+17&&e.dropped==BlockSamples&&e.reason==User);
 emit(f,frame,endFrame(frame,sizeof frame,seq++,e));assert(!q.finish(e));if(f)fclose(f);
 assert(q.start(43));q.fault();assert(q.finish(e)&&e.faults==1&&e.reason==CaptureFault);
 assert(q.start(44));assert(!q.push(nullptr,1));assert(q.finish(e)&&e.reason==CaptureFault);
 assert(q.start(45));for(unsigned i=0;i<Rate*MaxSeconds/BlockSamples+1;++i){q.push(samples,BlockSamples);q.pop(b);}assert(q.finish(e)&&e.total==Rate*MaxSeconds&&e.reason==Limit&&e.dropped==0);
 assert(q.start(46));q.push(samples,1);q.abandon();assert(q.start(47));q.stop(Power);assert(q.finish(e)&&e.session==47&&e.total==0&&e.reason==Power);
 assert(crc32(reinterpret_cast<const uint8_t*>("123456789"),9)==0xcbf43926u);
 assert(!audioFrame(frame,1,1,1,b));assert(!startFrame(frame,sizeof frame,0));
 printf("PASS: recording session, queue overflow/sample gap, exact cap, capture fault, stop, abandon, PCM and CRC; queue %zu bytes\n",sizeof q);
}
