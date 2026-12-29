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
  puts("PASS: gestures, debounce, wraparound, filter sanity, digital ceiling");
}
