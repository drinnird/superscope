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
}
