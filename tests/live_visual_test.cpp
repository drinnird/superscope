#include "live_visual.h"
#include <cassert>
#include <cstdio>
using namespace ssvisual;
int main(){
  PeakReducer reducer;int16_t in[256]={},out[3]={};in[70]=-200;in[230]=500;
  assert(reducer.feed(in,256,out)==1&&out[0]==-200);
  assert(reducer.feed(in,256,out)==1&&out[0]==500);
  reducer.reset();assert(reducer.feed(in,179,out)==0);
  WaveHistory wave;int16_t copy[Width]={};wave.clear(16);int16_t peaks[]={-300,512};wave.append(peaks,2,100);
  assert(wave.copy(copy,16,101)==2&&copy[238]==-300&&copy[239]==512&&peakScale(copy,2)==512);
  assert(wave.copy(copy,17,101)==0&&wave.copy(copy,16,601)==0);
  for(unsigned i=0;i<300;++i){int16_t v=i;wave.append(&v,1,100+i);}assert(wave.copy(copy,16,399)==240&&copy[0]==60&&copy[239]==299);
  wave.clear(17);assert(wave.copy(copy,17,399)==0);
  SpectrumMailbox mail;for(int i=0;i<4;++i)mail.feed(in,256,25,100);assert(mail.available()&&mail.token()==25&&mail.at()==100);
  mail.feed(in,256,41,200);assert(mail.token()==25);mail.release();mail.feed(in,256,41,201);mail.fault();
  for(int i=0;i<3;++i){mail.feed(in,256,41,202);}assert(!mail.available());mail.feed(in,256,41,203);assert(mail.available()&&mail.token()==41);mail.release();
  Waterfall w;w.clear(25);ssspectrum::Result r;r.varying=true;for(auto& d:r.db)d=-45;w.append(r,100,41);assert(!w.valid());w.append(r,100,25);assert(w.valid()&&w.at(108,0,100)==0&&w.at(109,0,100)==3);w.expire(601);assert(!w.valid());
  w.clear(25);w.append(r,100,25);w.append(r,300,25);
  assert(w.at(107,0,300)==3&&w.at(108,0,300)==0&&w.at(109,0,300)==3);
  assert(w.at(108,0,400)==3&&w.at(109,0,400)==0);
  assert(w.group(107,110,0,300)==3);
  for(unsigned level=0;level<3;++level)for(bool pulm:{false,true}){
    const auto res=resolution(level,pulm);assert(res.bands<=(pulm?24u:48u)&&res.columns<=Columns);
    for(unsigned i=0;i<res.columns;++i)assert(edge(i+1,res.columns,220)>edge(i,res.columns,220));
    for(unsigned i=0;i<res.bands;++i)assert(edge(i+1,res.bands,pulm?24:48)>edge(i,res.bands,pulm?24:48));
    assert(Width%res.waveStep==0&&edge(res.columns,res.columns,Columns)==Columns);
  }
  TimedHistory<uint8_t> timed(255);timed.put(100,42);timed.put(190,43);assert(timed.at(109,190)==43);timed.put(11200,7);assert(timed.at(108,11200)==255&&timed.at(109,11200)==7);timed.put(50,8);assert(timed.at(109,50)==8&&timed.at(108,50)==255);
  assert(groupPeak(peaks,0,2)==512&&groupPeak(peaks,0,1)==-300);
  assert(colorIndex(-90)==1&&colorIndex(-45)==3&&colorIndex(0)==5);
  // One spectral snapshot per time bucket; a new token resets that gate.
  for(int i=0;i<4;++i){mail.feed(in,256,57,400);}assert(mail.available());mail.release();
  for(int i=0;i<4;++i){mail.feed(in,256,57,450);}assert(!mail.available());
  for(int i=0;i<4;++i){mail.feed(in,256,57,500);}assert(mail.available());mail.release();
  BreathHistory breath;breath.clear(17);
  // -20 and -40 dBFS must differ by 20 dB, regardless of neighboring levels.
  for(unsigned i=0;i<5;++i)breath.feed(17,i,100+i*20,3276.8f,true);
  assert(breath.at(109)==70);
  for(unsigned i=5;i<10;++i)breath.feed(17,i,100+i*20,327.68f,true);
  assert(breath.at(108)==70&&breath.at(109)==50);
  assert(breath.group(108,110,280)==70&&breath.at(108,380)==50&&breath.at(109,380)==BreathHistory::Missing);
  for(unsigned i=10;i<15;++i)breath.feed(17,i,100+i*20,3276.8f,i!=12);
  assert(breath.at(109)==BreathHistory::Missing&&breath.at(107)==70);
  for(unsigned i=15;i<20;++i)breath.feed(17,i,100+i*20,0.f,true);
  assert(breath.at(109)==0);
  breath.feed(18,20,500,1000,true);assert(breath.at(109)==0);
  breath.feed(17,21,520,32768.f,true);assert(!breath.valid());
  for(unsigned i=22;i<26;++i)breath.feed(17,i,520+(i-21)*20,32768.f,true);
  assert(breath.at(109)==90);breath.expire(1200);assert(!breath.valid());
  printf("PASS: peak reducer, fixed respiratory dBFS scale/gaps, waveform autoscale, history rollover, stale/epoch rejection, FFT mailbox ownership; static visual state %zu bytes, FFT scratch %zu bytes\n",sizeof(WaveHistory)+sizeof(SpectrumMailbox)+sizeof(Waterfall)+sizeof(BreathHistory),sizeof(ssspectrum::FFT));
}
