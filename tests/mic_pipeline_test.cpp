#include "mic_pipeline.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace ssmic;
static double response(Profile p, double hz, int amplitude){
  Pipeline pipe;BlockStats st;int16_t in[BlockSamples],out[BlockSamples*2];double energy=0;size_t n=0;
  for(unsigned block=0;block<400;++block){
    for(unsigned i=0;i<BlockSamples;++i)in[i]=int16_t(amplitude*sin(6.283185307179586*hz*(block*BlockSamples+i)/Rate));
    assert(pipe.process(in,BlockSamples,out,p,st));
    for(unsigned i=0;i<BlockSamples;++i){assert(out[2*i]==out[2*i+1]);assert(abs(int(out[2*i]))<=8192);if(block>=200){energy+=double(out[2*i])*out[2*i];++n;}}
  }return sqrt(energy/n);
}
int main(){
  Profile p{20,800,0};auto u=unpack(pack({150,8000,60}));assert(u.low==150&&u.high==8000&&u.gain==60);
  Pipeline pipe;BlockStats st;int16_t in[BlockSamples]{},out[BlockSamples*2]{};
  assert(!pipe.process(in,0,out,p,st));assert(!pipe.process(in,BlockSamples+1,out,p,st));assert(!pipe.process(in,1,out,{0,800,0},st));
  assert(pipe.process(in,BlockSamples,out,p,st)&&st.zeros==BlockSamples&&st.dbfs==-99);
  for(unsigned i=0;i<BlockSamples;++i)in[i]=i%2?32767:-32768;
  assert(pipe.process(in,BlockSamples,out,p,st)&&st.inputClips==BlockSamples&&st.minimum==-32768&&st.maximum==32767);
  double pass=response(p,100,1000),low=response(p,5,1000),high=response(p,4000,1000),gain=response({20,800,20},100,100);
  assert(pass>650&&pass<750&&low<pass*.1&&high<pass*.1&&gain>650&&gain<750);
  assert(response({20,800,60},100,2000)<8192);
  // Profile change stays bounded; raw stats invariant under gain/filter settings.
  for(unsigned i=0;i<BlockSamples;++i)in[i]=int16_t(int(i)-128);
  assert(pipe.process(in,BlockSamples,out,p,st));auto raw=st;
  assert(pipe.process(in,BlockSamples,out,{50,4000,60},st));assert(raw.rms==st.rms&&raw.mean==st.mean&&raw.dbfs==st.dbfs);
  for(auto x:out)assert(abs(int(x))<=8192);
  printf("PASS: PCM block validation, stereo duplication, raw metrics, filter response (100 Hz %.1f / 5 Hz %.1f / 4 kHz %.1f), manual gain, profile changes and digital ceiling\n",pass,low,high);
}
