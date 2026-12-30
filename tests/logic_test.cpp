#include "logic.h"
#include <cassert>
#include <cstdio>
int main(){
  using G=Gesture;
  Buttons b;
  assert(b.tick(1,0,100)==G::None);
  assert(b.tick(0,0,200)==G::UpTap);
  assert(b.tick(0,1,300)==G::None);
  assert(b.tick(0,1,800)==G::DownHold);
  assert(b.tick(0,1,1000)==G::None);
  assert(b.tick(0,1,1050)==G::DownHold);
  assert(b.tick(0,0,1100)==G::None);
  assert(b.tick(1,0,2000)==G::None);
  assert(b.tick(1,1,2070)==G::None);
  assert(b.tick(1,1,3570)==G::BothHold);
  assert(b.tick(1,0,3580)==G::None);
  assert(b.tick(0,0,3600)==G::None);
  assert(b.tick(1,1,4000)==G::None);
  assert(b.tick(0,1,4100)==G::BothTap);
  assert(b.tick(0,0,4200)==G::None);
  assert(wrapIndex(-1,5)==4 && wrapIndex(5,5)==0);
  Debounce d; assert(!d.tick(true,0)); assert(!d.tick(true,29)); assert(d.tick(true,30));
  Biquad hi,lo; hi.configure(44100,20,true);lo.configure(44100,800,false);
  float y=0;for(int i=0;i<44100;i++)y=hi.step(1000);assert(fabs(y)<1);
  float a=0;for(int i=0;i<44100;i++){float v=lo.step(1000*sinf(i*6.2831853f*100/44100));if(i>22050)a=std::max(a,fabsf(v));}assert(a>950&&a<1050);
  assert(limitedPCM(40000)==8192&&limitedPCM(-40000)==-8192);
  VolumePopup popup;
  popup.show(true,true,false,500);assert(popup.visible(5000));
  assert(popup.update(false,false,5001));assert(popup.visible(6000));
  assert(popup.update(false,false,6001));assert(!popup.visible(6001));
  popup.show(false,false,true,7000);popup.update(false,false,7100);
  popup.show(false,false,true,7500);popup.update(false,false,8000);
  assert(popup.visible(8999));assert(popup.update(false,false,9000));
  popup.show(true,false,false,UINT32_MAX-100);assert(popup.visible(898));assert(popup.update(false,false,899));
  popup.show(true,true,false,0);popup.cancel();assert(!popup.visible(0));
  int peak=0,nonzero=0;for(unsigned i=0;i<44100;i++){int v=connectionNote(i,44100);peak=std::max(peak,abs(v));if(v)nonzero++;}
  assert(peak>900&&peak<=1024&&nonzero>20000);assert(connectionNote(0,44100)==0);
  assert(connectionNote(44100*16/100,44100)==0);assert(connectionNote(44100*82/100,44100)==0);
  AudioTestLoop loop;
  loop.setGain(0); int lowPeak=0, highPeak=0, maxPeak=0;
  unsigned period=44100*90/100;
  for(unsigned i=0;i<period;i++)lowPeak=std::max(lowPeak,abs((int)loop.next(44100)));
  assert(loop.frame==0 && lowPeak>230 && lowPeak<=256);
  loop.setGain(12);
  for(unsigned i=0;i<period;i++)highPeak=std::max(highPeak,abs((int)loop.next(44100)));
  assert(loop.frame==0 && highPeak>lowPeak*3.5 && highPeak<lowPeak*4.2);
  loop.setGain(30);
  for(unsigned i=0;i<period*3;i++)maxPeak=std::max(maxPeak,abs((int)loop.next(44100)));
  assert(loop.frame==0 && maxPeak>7000 && maxPeak<=8192);
  loop.reset();loop.setGain(30);assert(loop.next(44100)==0);
  assert(loop.gain<1); // smooth start even at max gain
  puts("PASS: audio loop wraparound, gain response, startup ramp and peak limit");
  puts("PASS: gestures, debounce, wraparound, filter sanity, digital ceiling, overlay timing, chime bounds");
  IdlePower power;power.activity(100);
  assert(!power.due(300099,5)&&power.due(300100,5));
  power.startWarning(300100);assert(power.seconds(300100)==10);
  assert(power.seconds(309100)==1&&!power.expired(310099));
  assert(power.expired(310100)&&power.seconds(310100)==0);
  power.activity(309999);assert(!power.warning&&!power.due(369998,1)&&power.due(369999,1));
  power.activity(UINT32_MAX-50);assert(!power.due(59948,1)&&power.due(59949,1));
  power.startWarning(UINT32_MAX-20);assert(!power.expired(9978)&&power.expired(9979));
  assert(retryDelayMs(1)==1000&&retryDelayMs(2)==2000&&retryDelayMs(3)==5000&&retryDelayMs(6)==10000);
  const unsigned fs=44100;int groups=0;bool was=false;int maxAlert=0;
  // Measure occupied 10-ms windows, ignoring zero crossings within each beep.
  for(unsigned ms=0;ms<2300;ms+=10){bool active=false;for(unsigned i=fs*ms/1000;i<fs*(ms+10)/1000;i++){int16_t w=warningNote(i,fs);active|=w!=0;maxAlert=std::max(maxAlert,abs((int)w));assert(abs((int)mixWarning(8000,w))<=8192);}if(active&&!was)groups++;was=active;}
  assert(groups==6&&maxAlert>900&&maxAlert<=1024);
  assert(warningNote(fs,fs)==0&&warningNote(fs*215/100,fs)==0);
  assert(mixWarning(1234,0)==1234&&mixWarning(1000,500)==1500);
  puts("PASS: inactivity timeout, reset/cancel, countdown, rollover, retry delays, six-beep envelope and mixed limiter");
}
