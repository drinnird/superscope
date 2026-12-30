#include "native_volume.h"
#include "logic.h"
#include <cassert>
#include <cstdio>
using namespace ssvolume;
int main(){
 for(int p=0;p<=100;++p)assert(fromWire(toWire(p))==p);
 assert(toWire(-1)==0&&toWire(101)==127);
 for(int c=0;c<=1;++c){assert(softwareScale(0,c)==0&&softwareScale(100,c)==1);for(int p=1;p<=100;p++)assert(softwareScale(p,c)>softwareScale(p-1,c));}
 assert(softwareScale(50,1)<softwareScale(50,0));
 Session s;s.begin(100,Auto,true);assert(s.target(20)==-1&&s.wants(20)&&!s.expired(3099)&&s.expired(3100));
 s.request(20,110);assert(!s.wants(40)&&s.target(40)==-1&&s.expired(1610));
 assert(s.ack(toWire(20)));assert(s.active==Remote&&s.target(20)==100&&s.target(0)==0);
 assert(!s.wants(20)&&s.wants(25));assert(s.target(10)>0&&s.target(10)<100);s.request(10,200);assert(s.target(10)>0&&s.target(10)<100);assert(!s.notify(80));
 assert(s.ack(toWire(10)));assert(s.target(10)==100);assert(!s.notify(toWire(10)));assert(s.notify(64));assert(s.confirmed==64&&!s.wants(fromWire(64)));
 s.request(0,300);assert(!s.ack(30)&&s.active==Local&&s.blocked&&!s.wants(80));
 s.begin(400,Software,true);assert(s.active==Local&&s.target(50)==50&&!s.wants(50));
 s.begin(400,Auto,false);assert(s.active==Local&&s.target(30)==30);
 s.begin(0xfffffff0u,Native,true);assert(!s.expired(0xfffffff5u)&&s.expired(0xfffffff0u+3000u));
 s.request(50,0xfffffff0u);assert(s.expired(0xfffffff0u+1500u));s.fallback();assert(!s.ack(64)&&s.target(50)==50);
 s.begin(0,Auto,true);s.request(10,0);assert(!s.ack(100)&&s.target(10)==10);
 // An acknowledged native session stays audible at every nonzero step.
 s.begin(0,Auto,true);s.request(100,0);assert(s.ack(127));
 for(int p=95;p>0;p-=5){assert(s.target(p)>0&&s.target(p)<100);s.request(p,100);assert(s.target(p)>0);assert(s.alertTarget(p)==s.target(p));assert(s.ack(toWire(p)));assert(s.target(p)==100);}
 assert(s.target(0)==0&&s.alertTarget(0)==0);
 // A newly requested decrease while an increase is outstanding uses the larger possible sink value.
 s.request(80,200);assert(s.target(20)>0&&s.target(20)<30);assert(s.ack(toWire(80)));assert(s.target(20)<30);
 s.request(20,300);assert(s.ack(toWire(20)));assert(s.target(20)==100);
 s.begin(0,Software,true);assert(s.alertTarget(5)==100&&s.alertTarget(0)==0);
 ListeningLevel smooth;for(int i=0;i<10000;i++)smooth.nextScale(1);
 float previous=smooth.level;for(int i=0;i<10000;i++){float next=smooth.nextScale(.5f);assert(next>0&&next<=previous&&previous-next<.001f);previous=next;}
 assert(fabsf(smooth.level-.5f)<.001f);for(int i=0;i<20000;i++)smooth.nextScale(0);assert(smooth.level==0);
 ListeningLevel ramp;assert(ramp.nextScale(1)<.01f);for(int i=0;i<10000;i++)ramp.nextScale(1);assert(ramp.level>.99f&&ramp.level<=1);ramp.reset();assert(ramp.level==0);
 // Rapid taps: one final hardware command, no local silent gap.
 s.begin(0,Auto,true);assert(s.ready(50,0));s.request(50,0);assert(s.ack(toWire(50)));
 assert(!s.ready(45,200));assert(!s.ready(40,250));assert(!s.ready(35,300));
 assert(!s.acceptNotification(toWire(45),35)); // do not overwrite unsent local edit
 assert(s.target(35)>0&&s.target(35)<100);
 assert(!s.ready(35,419));assert(s.ready(35,420));s.request(35,420);
 assert(!s.ready(30,450));assert(!s.acceptNotification(toWire(35),30));assert(s.ack(toWire(35)));
 assert(!s.ready(30,599));assert(s.ready(30,600));s.request(30,600);assert(s.ack(toWire(30)));
 assert(s.ready(0,601));assert(s.target(0)==0);s.request(0,601);assert(s.ack(0));
 assert(s.acceptNotification(toWire(10),0));assert(s.confirmed==toWire(10));
 // Continuous burst gets a bounded send opportunity even without quiet time.
 s.begin(0,Auto,true);s.request(50,0);assert(s.ack(toWire(50)));
 for(uint32_t t=200;t<550;t+=50)assert(!s.ready(45-int((t-200)/50)*5,t));
 assert(s.ready(10,550));
 // Unsending the change cancels a batch; timer arithmetic survives wraparound.
 s.begin(0,Auto,true);s.request(50,0);assert(s.ack(toWire(50)));assert(!s.ready(45,200));assert(!s.ready(50,250));assert(!s.ready(50,600));
 s.begin(0xffffff00u,Auto,true);s.request(50,0xffffff00u);assert(s.ack(toWire(50)));assert(!s.ready(45,0xfffffff0u));assert(s.ready(45,0x68u));
 puts("Native volume policy tests passed (including coalescing, queued edit protection and zero)");
}
