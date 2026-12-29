#pragma once
#include <stdint.h>
#include <math.h>
#include <algorithm>

// Input-independent gesture state machine. Feed debounced, active-low buttons.
enum class Gesture { None, UpTap, DownTap, UpHold, DownHold, BothTap, BothHold };
struct Buttons {
  enum State { Idle, Single, Chord, WaitRelease } state=Idle;
  bool up=false, held=false;
  uint32_t started=0, repeated=0;
  Gesture tick(bool u, bool d, uint32_t now) {
    if(state==WaitRelease) { if(!u&&!d) state=Idle; return Gesture::None; }
    if(state==Idle) {
      if(!u&&!d) return Gesture::None;
      started=repeated=now; held=false; up=u;
      state=u&&d?Chord:Single; return Gesture::None;
    }
    uint32_t age=now-started;
    if(state==Chord) {
      if(!u || !d) { state=WaitRelease; return age>=1500?Gesture::BothHold:Gesture::BothTap; }
      if(age>=1500) {state=WaitRelease; return Gesture::BothHold;}
      return Gesture::None;
    }
    if(u&&d && !held && age<=120) { state=Chord; started=now; return Gesture::None; }
    if(!(up?u:d)) {
      state=(!u&&!d)?Idle:WaitRelease;
      if(!held) return age>=500?(up?Gesture::UpHold:Gesture::DownHold):(up?Gesture::UpTap:Gesture::DownTap);
      return Gesture::None;
    }
    if(age>=500 && (!held || now-repeated>=250)) {
      held=true; repeated=now; return up?Gesture::UpHold:Gesture::DownHold;
    }
    return Gesture::None;
  }
};
struct Debounce {
  bool raw=false,stable=false; uint32_t changed=0;
  bool tick(bool value,uint32_t now) {
    if(raw!=value){raw=value;changed=now;}
    if(now-changed>=30)stable=raw;
    return stable;
  }
};
inline int wrapIndex(int i,int n){return n>0?(i%n+n)%n:0;}
struct Biquad {
  float b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
  void configure(float fs,float hz,bool high) {
    const float w=6.28318530718f*hz/fs,c=cosf(w),s=sinf(w),a=s*0.70710678118f;
    const float norm=1/(1+a);
    b0=(high?(1+c):(1-c))*0.5f*norm;
    b1=(high?-(1+c):(1-c))*norm; b2=b0;
    a1=-2*c*norm;a2=(1-a)*norm;z1=z2=0;
  }
  float step(float x){float y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
};
inline int16_t limitedPCM(float x) {
  // Peak digital ceiling -12 dBFS, not a calibrated acoustic SPL limit.
  if(!isfinite(x))return 0;
  x=std::max(-8192.0f,std::min(8192.0f,x)); return (int16_t)x;
}
