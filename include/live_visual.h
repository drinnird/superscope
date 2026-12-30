#pragma once
// One capture producer, one display consumer. No capture allocations or waiting.
#include "live_spectrum.h"
#include <atomic>
#include <cstring>
#include <array>
namespace ssvisual {
constexpr unsigned Off=5, SpectrumFlag=8, Width=240, Columns=110, ColumnMs=100;
inline bool active(uint32_t token){return (token&7u)<Off;}
inline bool isSpectrum(uint32_t token){return active(token)&&(token&SpectrumFlag);}
class PeakReducer {
  unsigned n=0;int16_t peak=0;
public:
  void reset(){n=0;peak=0;}
  // Input limited to the existing 256-sample capture block; at most 2 peaks.
  unsigned feed(const int16_t* p,unsigned count,int16_t* out){unsigned used=0;
    for(unsigned i=0;i<count;++i){if(std::abs(int(p[i]))>std::abs(int(peak)))peak=p[i];
      if(++n==180){out[used++]=peak;n=0;peak=0;}}
    return used;}
};
// Caller serializes append/copy/clear with the existing short critical section.
class WaveHistory {
  int16_t data[Width]={};unsigned pos=0,used=0;uint32_t token=Off,last=0;
public:
  void clear(uint32_t t){pos=used=0;token=t;last=0;}
  void append(const int16_t* p,unsigned n,uint32_t at){for(unsigned i=0;i<n;++i){data[pos]=p[i];pos=(pos+1)%Width;if(used<Width)++used;}last=at;}
  unsigned copy(int16_t* out,uint32_t t,uint32_t now)const{
    if(t!=token||!used||int32_t(now-last)>500)return 0;
    for(unsigned i=0;i<used;++i)out[Width-used+i]=data[(pos+Width-used+i)%Width];
    return used;}
};
inline int peakScale(const int16_t* rightAligned,unsigned used){int maximum=128;
  for(unsigned i=Width-used;i<Width;++i)maximum=std::max(maximum,std::abs(int(rightAligned[i])));
  int scale=128;while(scale<maximum)scale*=2;return scale;}
// A fixed 11-second time axis, shared by spectral snapshots and RMS buckets.
// Time is the capture task's monotonic millisecond stamp, not sample-accurate sync.
struct Resolution { unsigned columns,bands,waveStep; };
inline Resolution resolution(unsigned level,bool pulmonary){
  return level==0?Resolution{28,12,4}:level==2?Resolution{110,pulmonary?24u:32u,1}:Resolution{55,24,2};
}
inline unsigned edge(unsigned i,unsigned groups,unsigned extent){return i*extent/groups;}
inline int16_t groupPeak(const int16_t* p,unsigned begin,unsigned end){int16_t peak=0;for(unsigned i=begin;i<end;++i)if(std::abs(int(p[i]))>std::abs(int(peak)))peak=p[i];return peak;}
// Fixed-size ring indexed by 100 ms ticks. Explicit holes, bounded catch-up.
template<class T> class TimedHistory {
  T data[Columns]{};unsigned pos=0,used=0;uint32_t tick=0;
  T missing;
public:
  explicit TimedHistory(const T& empty):missing(empty){}
  void clear(){pos=used=0;tick=0;}
  bool valid()const{return used!=0;}
  void put(uint32_t at,const T& value){
    const uint32_t t=at/ColumnMs;
    if(used&&(t<tick||t-tick>=Columns))clear(); // wrap or long discontinuity
    if(!used){data[0]=value;pos=1;used=1;tick=t;return;}
    if(t==tick){data[(pos+Columns-1)%Columns]=value;return;}
    while(++tick<t){data[pos]=missing;pos=(pos+1)%Columns;if(used<Columns)++used;}
    data[pos]=value;pos=(pos+1)%Columns;if(used<Columns)++used;
  }
  const T& at(unsigned x,uint32_t now)const{
    if(x>=Columns||!used||now/ColumnMs<tick)return missing;
    const uint32_t age=now/ColumnMs-tick;
    if(age>=Columns||x+age>=Columns||x+age<Columns-used)return missing;
    return data[(pos+x+age)%Columns];
  }
};
// Fixed digital scale: 5 consecutive 20 ms pre-gain RMS frames per column.
class BreathHistory {
public:
  static constexpr unsigned Count=Columns;
  static constexpr uint8_t Missing=255;
private:
  TimedHistory<uint8_t> values{uint8_t(255)};unsigned frames=0;
  uint32_t epoch=Off,next=0,last=0,completed=0;bool seen=false,bad=false;float power=0;
public:
  void clear(uint32_t t){epoch=t;values.clear();frames=0;seen=bad=false;power=0;last=completed=0;}
  void feed(uint32_t t,uint32_t index,uint32_t at,float rms,bool valid){
    if(t!=epoch)return;
    if(seen&&index!=next)clear(t);
    seen=true;next=index+1;last=at;
    if(!valid||!std::isfinite(rms)||rms<0)bad=true;else power+=rms*rms;
    if(++frames!=5)return;
    uint8_t value=Missing;
    if(!bad){const float db=10.f*log10f(std::max(power/(5.f*32768.f*32768.f),1e-9f));
      value=uint8_t(std::max(0.f,std::min(90.f,db+90.f))+.5f);}
    values.put(at,value);completed=at;frames=0;power=0;bad=false;
  }
  void expire(uint32_t now){if(seen&&int32_t(now-last)>500)clear(epoch);}
  bool valid()const{return values.valid();}
  uint8_t at(unsigned x)const{return values.at(x,completed);}
  uint8_t at(unsigned x,uint32_t now)const{return values.at(x,now);}
  uint8_t group(unsigned begin,unsigned end,uint32_t now)const{uint8_t peak=0;for(unsigned i=begin;i<end;++i){const auto v=at(i,now);if(v==Missing)return Missing;peak=std::max(peak,v);}return peak;}
};
class SpectrumMailbox {
  int16_t pcm[ssspectrum::N];unsigned fill=0;uint32_t producerToken=Off,frameToken=Off,stamp=0;
  std::atomic<bool> ready{false};bool published=false;uint32_t lastPublished=0;
public:
  // Only producer resets partial samples. Pending complete frame remains immutable.
  void fault(){fill=0;published=false;}
  void feed(const int16_t* p,unsigned n,uint32_t token,uint32_t at){
    if(token!=producerToken){producerToken=token;fill=0;published=false;}
    if(!isSpectrum(token)||ready.load(std::memory_order_acquire))return;
    if(!fill&&published&&at/ColumnMs==lastPublished/ColumnMs)return;
    unsigned count=std::min(n,ssspectrum::N-fill);
    std::memcpy(pcm+fill,p,count*sizeof(int16_t));fill+=count;
    if(fill==ssspectrum::N){frameToken=token;stamp=at;lastPublished=at;published=true;fill=0;ready.store(true,std::memory_order_release);}
  }
  bool available()const{return ready.load(std::memory_order_acquire);}
  const int16_t* data()const{return pcm;}
  uint32_t token()const{return frameToken;}
  uint32_t at()const{return stamp;}
  void release(){ready.store(false,std::memory_order_release);}
};
// Quantize directly to the fixed five LCD colors. Two 4-bit colors per byte;
// zero denotes missing data (not a measured quiet spectrum).
inline uint8_t colorIndex(float db){const unsigned v=unsigned(std::max(0.f,std::min(255.f,(db+90.f)*255.f/90.f)));return v>204?5:v>140?4:v>89?3:v>45?2:1;}
class Waterfall {
  using Column=std::array<uint8_t,(ssspectrum::Bands+1)/2>;
  TimedHistory<Column> history{Column{}};uint32_t token=Off,last=0;bool clip=false;
public:
  void clear(uint32_t t){history.clear();token=t;last=0;clip=false;}
  void expire(uint32_t now){if(history.valid()&&int32_t(now-last)>500)clear(token);}
  void append(const ssspectrum::Result& r,uint32_t at,uint32_t t){if(t!=token||!r.varying||!r.bands||r.bands>ssspectrum::Bands)return;
    Column c{};for(unsigned i=0;i<r.bands;++i)c[i/2]|=uint8_t(colorIndex(r.db[i])<<(4*(i%2)));
    history.put(at,c);last=at;clip=r.clipped;}
  bool valid()const{return history.valid();}
  bool clipped()const{return clip;}
  uint8_t at(unsigned x,unsigned band,uint32_t now)const{return band>=ssspectrum::Bands?0:uint8_t((history.at(x,now)[band/2]>>(4*(band%2)))&15);}
  uint8_t group(unsigned begin,unsigned end,unsigned band,uint32_t now)const{uint8_t peak=0;for(unsigned i=begin;i<end;++i)peak=std::max(peak,at(i,band,now));return peak;}
};
}
