#include "mic_pipeline.h"
#include <cassert>
#include <cstdio>
#include <cmath>
struct Legacy {
  Biquad hp,lp;int prevLow=-1,prevHigh=-1,prevGain=-1;
  float gain=1,desired=1;
  void process(const int16_t* in,size_t count,int16_t* out,ssmic::Profile p,ssmic::BlockStats& st){
    st={};
    if(int(p.low)!=prevLow||int(p.high)!=prevHigh){hp.configure(ssmic::Rate,p.low,true);lp.configure(ssmic::Rate,p.high,false);prevLow=p.low;prevHigh=p.high;}
    if(int(p.gain)!=prevGain){desired=powf(10,p.gain/20.0f);prevGain=p.gain;}
    float sq=0;
    for(size_t i=0;i<count;++i){int16_t raw=in[i];sq+=float(raw)*raw;if(abs(int(raw))>32000)++st.inputClips;
      float x=lp.step(hp.step(raw));gain+=(desired-gain)*.001f;float amplified=x*gain;
      if(fabsf(amplified)>8192)++st.limited;
      out[2*i]=out[2*i+1]=limitedPCM(amplified);}
    st.dbfs=int(std::max(-99.f,20*log10f(std::max(sqrtf(sq/count)/32768.0f,.000011f))));
  }
};
int main(){
  ssmic::StandardPipeline current;Legacy legacy;
  int16_t input[256],a[512],b[512];ssmic::BlockStats sa,sb;
  uint32_t rng=1;unsigned compared=0;
  for(unsigned n=0;n<1000;++n){
    ssmic::Profile p{n<500?20u:50u,n<500?800u:4000u,(n/100)%2?60u:0u};
    for(auto& v:input){rng=1664525u*rng+1013904223u;v=int16_t(rng>>16);}
    size_t count=n%256+1;assert(current.process(input,count,a,p,sa));legacy.process(input,count,b,p,sb);
    for(size_t i=0;i<2*count;++i){assert(a[i]==b[i]);++compared;}
    assert(sa.dbfs==sb.dbfs&&sa.inputClips==sb.inputClips&&sa.limited==sb.limited);
  }
  printf("PASS: standard DSP bit-for-bit regression against v0.1.8 (%u stereo sample values)\n",compared);
}
