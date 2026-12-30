#pragma once
// Portable PCM stage. No Bluetooth, allocations, I/O or automatic gain.
#include "logic.h"
#include <cstddef>
#include <cstdint>
namespace ssmic {
constexpr unsigned Rate=44100, BlockSamples=256;
struct Profile { unsigned low,high,gain; };
// Publish all three settings in one 32-bit atomic word at the task boundary.
inline uint32_t pack(Profile p){return p.low|(p.high<<8)|(p.gain<<22);}
inline Profile unpack(uint32_t word){return {word&255u,(word>>8)&16383u,(word>>22)&63u};}
inline bool valid(Profile p){return p.low>=10&&p.low<=150&&p.high>=200&&p.high<=8000&&p.high>p.low&&p.gain<=60;}
struct BlockStats {
  uint32_t samples=0, inputClips=0, limited=0, zeros=0;
  int32_t minimum=0,maximum=0;
  float rms=0, mean=0;
  int dbfs=-99;
};
template<bool Detailed> class BasicPipeline {
  Biquad hp,lp;
  Profile current{0,0,0};
  float gain=1, target=1, fade=0;
public:
  bool process(const int16_t* input,size_t count,int16_t* stereo,Profile p,BlockStats& stats){
    stats=BlockStats{};
    if(!input||!stereo||!count||count>BlockSamples||!valid(p))return false;
    if(p.low!=current.low||p.high!=current.high){hp.configure(Rate,p.low,true);lp.configure(Rate,p.high,false);fade=0;}
    if(p.gain!=current.gain)target=powf(10.f,p.gain/20.f);
    current=p;
    if(Detailed){stats.minimum=stats.maximum=input[0];}
    stats.samples=uint32_t(count);
    float square=0,sum=0;
    for(size_t i=0;i<count;++i){
      int raw=input[i];square+=float(raw)*raw;
      if(Detailed){sum+=raw;stats.minimum=std::min(stats.minimum,int32_t(raw));stats.maximum=std::max(stats.maximum,int32_t(raw));if(raw==0)++stats.zeros;}
      if(raw>32000||raw< -32000)++stats.inputClips;
      gain+=(target-gain)*.001f;
      float x=lp.step(hp.step(float(raw)))*gain;
      if(Detailed){fade+=(1.f-fade)*.001f;x*=fade;}
      if(fabsf(x)>8192.f)++stats.limited;
      int16_t v=limitedPCM(x);stereo[2*i]=stereo[2*i+1]=v;
    }
    if(Detailed){stats.mean=sum/count;}
    stats.rms=sqrtf(square/count);
    stats.dbfs=int(std::max(-99.f,20.f*log10f(std::max(stats.rms/32768.f,.000011f))));
    return true;
  }
};
using Pipeline=BasicPipeline<true>;
using StandardPipeline=BasicPipeline<false>; // Preserve the standard listening response.
// Classify only the observed PCM, never infer skin contact or mic presence.
inline const char* signalHint(uint32_t n,uint32_t zeros,int minValue,int maxValue){
  if(!n)return "NO_SAMPLES";
  if(zeros==n)return "ALL_ZERO";
  if(minValue==maxValue)return "CONSTANT";
  return "VARYING";
}
}
