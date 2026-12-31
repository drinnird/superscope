#pragma once
#include <stdint.h>
#include <math.h>
#include <algorithm>

// Input-independent gesture state machine. Feed debounced, active-low buttons.
enum class Gesture { None, UpTap, DownTap, UpHold, DownHold, BothTap, BothHold };
struct Buttons {
  enum State { Idle, Single, Chord, WaitRelease } state=Idle;
  bool up=false, held=false;
  uint32_t started=0;
  Gesture tick(bool u, bool d, uint32_t now) {
    if(state==WaitRelease) { if(!u&&!d) state=Idle; return Gesture::None; }
    if(state==Idle) {
      if(!u&&!d) return Gesture::None;
      started=now; held=false; up=u;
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
    if(age>=500 && !held) {
      held=true; return up?Gesture::UpHold:Gesture::DownHold;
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

// Keep the overlay visible while the initiating key is down and for 1000 ms
// after its debounced release. Unsigned elapsed arithmetic handles millis wrap.
struct VolumePopup {
  bool active=false, held=false, up=false; uint32_t released=0;
  void show(bool isUp,bool u,bool d,uint32_t now){active=true;up=isUp;held=up?u:d;released=now;}
  bool update(bool u,bool d,uint32_t now){
    if(!active)return false;
    if(held&&!(up?u:d)){held=false;released=now;return true;}
    if(!held&&now-released>=1000){active=false;return true;}
    return false;
  }
  bool visible(uint32_t now)const{return active&&(held||now-released<1000);}
  void cancel(){active=held=false;}
};
// Original soft C5-E5-G5-C6 chime; no stored audio or external assets.
// ~820 ms, fixed peak 1024 PCM (~-30 dBFS), independent of listening gain.
inline int16_t connectionNote(unsigned frame,unsigned fs){
  if(!fs)return 0;
  const unsigned slot=fs*18/100;
  if(!slot||frame>=fs*82/100)return 0;
  unsigned note=std::min(3u,frame/slot), n=frame-note*slot;
  unsigned duration=fs*(note==3?28:15)/100;
  if(n>=duration)return 0;
  const float freq[]={523.25f,659.25f,783.99f,1046.50f};
  float attack=std::min(1.0f,n/(fs*.012f));
  float decay=std::min(1.0f,(duration-n)/(fs*.045f));
  return (int16_t)(1024.0f*attack*decay*sinf(6.28318530718f*freq[note]*n/fs));
}

// Session-only audio test: repeat the original chime, with a short rest.
// Same dB gain as the selected listening mode, no mode filters. The source
// peak is 256 PCM, so even +30 dB stays below the existing digital ceiling.
struct AudioTestLoop {
  unsigned frame=0;
  float gain=0, target=1;
  int previousDb=-1;
  void reset(){frame=0;gain=0;previousDb=-1;target=1;}
  void setGain(int db){
    db=std::max(0,std::min(30,db));
    if(db!=previousDb){target=powf(10.0f,db/20.0f);previousDb=db;}
  }
  int16_t next(unsigned fs){
    if(!fs)return 0;
    gain+=(target-gain)*0.001f; // smooth gain changes, including startup
    const int16_t sample=limitedPCM(connectionNote(frame,fs)*0.25f*gain);
    if(++frame>=fs*90/100)frame=0;
    return sample;
  }
};

// Pure inactivity policy. All elapsed-time comparisons tolerate millis wrap.
struct IdlePower {
  uint32_t last=0, warningAt=0;
  bool warning=false;
  void activity(uint32_t now){last=now;warning=false;}
  void startWarning(uint32_t now){warning=true;warningAt=now;}
  bool due(uint32_t now,unsigned minutes)const{return !warning&&now-last>=minutes*60000u;}
  bool expired(uint32_t now)const{return warning&&now-warningAt>=10000u;}
  unsigned seconds(uint32_t now)const{return !warning||expired(now)?0:(10000u-(now-warningAt)+999u)/1000u;}
};
inline unsigned retryDelayMs(unsigned failures){return failures<=1?500:failures==2?1000:failures<=5?5000:10000;}
// Wait for continuous stream + volume readiness before requesting a one-shot
// connection chime. Unsigned elapsed time remains valid across millis rollover.
struct ConnectionChimeDelay {
  static constexpr uint32_t settleMs=850;
  bool pending=false,settling=false;
  uint32_t readyAt=0;
  void arm(){pending=true;settling=false;}
  void cancel(){pending=false;settling=false;}
  bool poll(uint32_t now,bool ready){
    if(!pending)return false;
    if(!ready){settling=false;return false;}
    if(!settling){readyAt=now;settling=true;return false;}
    if(now-readyAt<settleMs)return false;
    cancel();return true;
  }
};
// Six soft 880 Hz beeps at 0,250,500,1500,1750,2000 ms. No hard edges.
inline int16_t warningNote(unsigned frame,unsigned fs){
  if(!fs)return 0;
  const unsigned starts[]={0,250,500,1500,1750,2000};
  unsigned duration=fs*150/1000;
  for(unsigned ms:starts){unsigned start=fs*ms/1000;if(frame<start||frame-start>=duration)continue;
    unsigned n=frame-start;float env=std::min(1.0f,std::min(n/(fs*.008f),(duration-n)/(fs*.012f)));
    return (int16_t)(1024.0f*env*sinf(6.28318530718f*880.0f*n/fs));}
  return 0;
}
// Add the alert after listening gain, reserve headroom when necessary.
inline int16_t mixWarning(int16_t base,int16_t alert){return limitedPCM((float)base+alert);}

// Global digital listening attenuation. Never increases signal above the peak limit.
inline int stepVolume(int current,int delta){return std::max(0,std::min(100,current+delta));}
struct ListeningLevel {
  float level=0;
  void reset(){level=0;}
  float nextScale(float target){level+=(target-level)*.001f;if(target==0&&level<1.0f/8192)level=0;return level;}
  float next(int pct){return nextScale(std::max(0,std::min(100,pct))*.01f);}
};
// 30% corresponds to the original chime amplitude. Independent of listening gain/volume.
inline int16_t notificationPCM(int16_t sample,int pct){return limitedPCM(sample*(std::max(0,std::min(50,pct))/30.0f));}
