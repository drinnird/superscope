#pragma once
// Independent research-only acoustic features. No clinical classifications.
#include "mic_pipeline.h"
#include <atomic>
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace ssanalysis {
constexpr unsigned FrameSamples=ssmic::Rate/50, FrameHz=50;
enum Mode : uint8_t { Cardiac=0, Pulmonary=1, Bowel=2, Vascular=3, Wideband=4, Off=5 };
enum Status : uint8_t { Waiting, Invalid, Uncertain, Estimate, Candidates };
enum Quality : uint8_t { Collecting, Usable, Weak, Interference, Clipped, Constant, Gap, Stale };
inline const char* qualityText(Quality q){switch(q){
  case Usable:return "PCM OK";case Weak:return "LOW LEVEL";case Interference:return "ARTIFACT";
  case Clipped:return "INPUT CLIP";case Constant:return "NO VARIATION";case Gap:return "CAPTURE GAP";
  case Stale:return "STALE PCM";default:return "COLLECTING";}}
// One second of quality evidence; no inference of physical chestpiece contact.
class QualityWindow {
  uint8_t ring[FrameHz]={},counts[8]={};unsigned pos=0,used=0;
public:
  void reset(){pos=used=0;for(auto& n:counts)n=0;}
  void push(Quality q){if(used==FrameHz)--counts[ring[pos]];else ++used;ring[pos]=q;++counts[q];pos=(pos+1)%FrameHz;}
  Quality get()const{for(Quality q:{Stale,Gap,Clipped,Constant,Interference})if(counts[q])return q;
    if(used<FrameHz)return Collecting;
    return counts[Weak]*5>=used*4?Weak:Usable;}
  unsigned coverage()const{return used?100u*(counts[Usable]+counts[Weak])/used:0;}
};
enum PhaseKind : uint8_t { NoPhase, CardiacCandidate, BreathActiveQuiet, BreathTwoLobes };
// Ordered durations of an averaged cycle, not a live phase cursor. Cardiac: S1?,
// inter-sound interval, S2?, inter-sound interval. Respiratory: acoustic A/quiet/B/quiet.
struct Phase { PhaseKind kind=NoPhase; uint16_t ms[4]={}; uint8_t support=0; };
struct Frame { uint32_t epoch=0, index=0, at=0; float energy=0; bool valid=false; uint16_t tonalHz=0; bool burst=false, artifact=false; Quality fault=Constant; };
// Single producer / single consumer; no allocation, blocking or overwriting.
class FrameQueue {
  static constexpr unsigned Capacity=64;
  Frame frames[Capacity];
  std::atomic<unsigned> head{0},tail{0};
public:
  bool push(const Frame& f){unsigned h=head.load(std::memory_order_relaxed),n=(h+1)%Capacity;
    if(n==tail.load(std::memory_order_acquire))return false;
    frames[h]=f;head.store(n,std::memory_order_release);return true;}
  bool pop(Frame& f){unsigned t=tail.load(std::memory_order_relaxed);
    if(t==head.load(std::memory_order_acquire))return false;
    f=frames[t];tail.store((t+1)%Capacity,std::memory_order_release);return true;}
};
// Capture-task-owned bandpass and nonoverlapping 20 ms RMS features.
// Fixed analysis bands, independent of listening settings; decimation only for pulmonary tonal features.
class Extractor {
  Biquad hp,lp,antiAlias;
  uint32_t epoch=0,index=0;
  unsigned n=0;float sum=0,rawSum=0,rawSquare=0,part=0,peakPart=0;
  static constexpr unsigned Decimation=6, ToneN=FrameSamples/Decimation;
  static_assert(FrameSamples%Decimation==0,"whole feature frame");
  float tone[ToneN];
  // A short normalized autocorrelation, not a validated wheeze classifier.
  unsigned tonalFrequency()const{
    constexpr unsigned rate=ssmic::Rate/Decimation;
    float c[21]={};float best=0;
    for(unsigned lag=3;lag<=20;++lag){float xy=0,xx=0,yy=0;
      for(unsigned i=lag;i<ToneN;++i){float a=tone[i],b=tone[i-lag];xy+=a*b;xx+=a*a;yy+=b*b;}
      if(xx>0&&yy>0)c[lag]=xy/sqrtf(xx*yy);
      if(lag>=4&&lag<=18)best=std::max(best,c[lag]);}
    if(best<.86f)return 0;
    for(unsigned lag=4;lag<=18;++lag)if(c[lag]>=best*.95f&&c[lag]>=c[lag-1]&&c[lag]>=c[lag+1])return rate/lag;
    return 0;
  }
  int minimum=32767,maximum=-32768;bool clipped=false;
  void clear(){n=0;sum=rawSum=rawSquare=part=peakPart=0;minimum=32767;maximum=-32768;clipped=false;}
public:
  void reset(uint32_t token){epoch=token;index=0;clear();unsigned mode=token&7u;
    hp.configure(ssmic::Rate,mode==Cardiac?25:mode==Pulmonary?100:mode==Vascular?40:mode==Wideband?20:80,true);
    lp.configure(ssmic::Rate,mode==Cardiac?400:mode==Pulmonary?2500:mode==Vascular?800:mode==Wideband?8000:2000,false);
    if(mode==Pulmonary)antiAlias.configure(ssmic::Rate,2200,false);}
  bool feed(const int16_t* p,unsigned count,uint32_t token,uint32_t at,FrameQueue& q){
    if(token!=epoch)reset(token);
    if((token&7u)==Off)return true;
    bool ok=true;const unsigned mode=token&7u;
    for(unsigned i=0;i<count;++i){int x=p[i];minimum=std::min(minimum,x);maximum=std::max(maximum,x);clipped|=x>32000||x< -32000;
      float y=lp.step(hp.step(float(x)));float power=y*y;sum+=power;
      rawSum+=x;rawSquare+=float(x)*x;
      if(mode==Pulmonary){float z=antiAlias.step(y);if(n%Decimation==0)tone[n/Decimation]=z;
        part+=power;if((n+1)%(FrameSamples/6)==0){peakPart=std::max(peakPart,part);part=0;}}
      if(++n==FrameSamples){Frame f;f.epoch=epoch;f.index=index++;f.at=at;f.energy=sqrtf(sum/FrameSamples);
        f.valid=!clipped&&maximum-minimum>=2&&std::isfinite(f.energy);f.fault=clipped?Clipped:Constant;
        if(f.valid){float rawMean=rawSum/FrameSamples;float rawAC=std::max(0.f,rawSquare/FrameSamples-rawMean*rawMean);
          f.artifact=fabsf(rawMean)>8000.f||(mode!=Wideband&&rawAC>90000.f&&sum/FrameSamples<rawAC*.0144f);
          if(mode==Pulmonary&&!f.artifact&&f.energy>=12.f){f.tonalHz=uint16_t(tonalFrequency());f.burst=sum>0&&peakPart>=sum*.55f;}}
        if(!q.push(f))ok=false;
        clear();}
    }
    return ok;
  }
};
struct Result { Status status=Waiting; unsigned rate=0,events=0,seconds=0; float periodicity=0; unsigned rollingEvents=0, rollingSeconds=0, meanEventMs=0, shortIntervalMs=0, longIntervalMs=0, tonalEvents=0, transientEvents=0, artifactFrames=0; Phase phase; Quality quality=Collecting; unsigned coverage=0; };
// Main-loop owned; retains at most 600 feature values (12s cardiac / 30s pulmonary).
class Engine {
  float history[600]={};unsigned used=0,pos=0,sub=0;float subSum=0;
  uint32_t epoch=0,next=0,lastAt=0;bool seen=false;
  unsigned elapsed=0,events=0,active=0,quiet=0;float floor=0;bool inEvent=false;
  // One-second event-completion bins; bounded even for long observations.
  uint8_t eventBins[60]={}; unsigned eventFrames=0,eventDurationFrames=0;
  Result result;
  QualityWindow quality;
  float pulmonaryFloor=0;unsigned pulmonaryWarm=0,toneRun=0,lastTone=0,burstRun=0,toneGuard=0;
  bool toneCounted=false;
  void clearDetection(){toneRun=lastTone=burstRun=toneGuard=0;toneCounted=false;}
  void pulmonary(const Frame& f){
    if(pulmonaryWarm<100){++pulmonaryWarm;pulmonaryFloor+=(f.energy-pulmonaryFloor)/pulmonaryWarm;return;}
    bool loud=f.energy>=std::max(12.f,pulmonaryFloor*2.5f);
    bool tonal=loud&&f.tonalHz;
    if(tonal){
      if(!toneRun||f.tonalHz*100u<lastTone*80u||f.tonalHz*100u>lastTone*120u){toneRun=0;toneCounted=false;}
      lastTone=f.tonalHz;if(toneRun<5)++toneRun;
      if(toneRun>=5&&!toneCounted){++result.tonalEvents;toneCounted=true;}
    }else{toneRun=lastTone=0;toneCounted=false;}
    // A tonal onset or tail can resemble a transient; suppress ambiguous overlap.
    if(tonal){burstRun=0;toneGuard=2;}
    else if(toneGuard){--toneGuard;burstRun=0;return;}
    bool burst=loud&&f.burst&&!tonal;
    if(burst){if(burstRun<3)++burstRun;}
    else if(burstRun){if(burstRun<=2)++result.transientEvents;burstRun=0;}
    if(!tonal&&!burst)pulmonaryFloor+=.015f*(f.energy-pulmonaryFloor);
  }
  unsigned mode()const{return epoch&7u;}
  unsigned window()const{return mode()==Pulmonary?300:600;}
  float sample(unsigned i)const{unsigned j=pos+i;return history[j>=window()?j-window():j];}
  void append(float v){history[pos]=v;pos=(pos+1)%window();if(used<window())++used;}
  void bowel(float v){
    ++elapsed;result.seconds=elapsed/FrameHz;
    if(elapsed<=100){floor+=(v-floor)/elapsed;result.status=Waiting;return;}
    unsigned bin=(eventFrames/FrameHz)%60;
    if(eventFrames%FrameHz==0){result.rollingEvents-=eventBins[bin];eventBins[bin]=0;}
    ++eventFrames;result.rollingSeconds=std::min(60u,eventFrames/FrameHz);
    float threshold=std::max(12.f,floor*3.5f);
    if(v>=threshold){if(!inEvent){inEvent=true;active=0;quiet=0;}if(active<1000)++active;quiet=0;}
    else if(inEvent){if(++quiet>=3){if(active>=2&&active<=50){++events;++eventBins[bin];++result.rollingEvents;eventDurationFrames+=active;result.meanEventMs=unsigned(20ull*eventDurationFrames/events);}inEvent=false;active=quiet=0;}}
    else floor+=.015f*(v-floor);
    result.status=Candidates;result.events=events;
  }
  bool fold(float period,float* phase,unsigned bins)const{
    uint16_t counts[100]={};
    for(unsigned i=0;i<used;++i){unsigned b=unsigned(fmodf(i,period)*bins/period);if(b>=bins)b=bins-1;phase[b]+=sample(i);++counts[b];}
    for(unsigned i=0;i<bins;++i){if(!counts[i])return false;phase[i]/=counts[i];}return true;
  }
  // Circular active regions around the folded breath energy. Direction is not
  // observable from amplitude alone, so never equate A/B with inspiration/expiration.
  void breathPhases(float period){
    unsigned bins=unsigned(period+.5f);if(bins<12||bins>100)return;
    float phase[100]={};if(!fold(period,phase,bins))return;
    float lo=phase[0],hi=lo;unsigned start=0;
    for(unsigned i=1;i<bins;++i){if(phase[i]<lo){lo=phase[i];start=i;}hi=std::max(hi,phase[i]);}
    if(hi<12||hi<2*lo)return;
    const float threshold=lo+.35f*(hi-lo);
    unsigned runs[4]={},n=0,k=0;
    // Start at a quiet bin, advance to first active lobe. Walk one entire cycle.
    while(k<bins&&phase[(start+k)%bins]<threshold)++k;
    if(k==bins)return;
    start=(start+k)%bins;bool on=true;
    for(k=0;k<bins;++k){bool a=phase[(start+k)%bins]>=threshold;
      if(a!=on){if(++n>=4)return;on=a;}
      ++runs[n];}
    if(n!=1&&n!=3)return;
    for(unsigned i=0;i<=n;++i)if(runs[i]<2)return;
    // Confirm the template's active/quiet contrast in complete individual cycles.
    unsigned cycles=0,support=0;
    for(float base=0;base+period<=used;base+=period){float sum[4]={};unsigned count[4]={};
      for(unsigned i=unsigned(ceilf(base));i<unsigned(ceilf(base+period))&&i<used;++i){
        unsigned b=unsigned((i-base)*bins/period);if(b>=bins)b=bins-1;
        unsigned d=(b+bins-start)%bins,j=0;while(j<n&&d>=runs[j]){d-=runs[j];++j;}sum[j]+=sample(i);++count[j];}
      bool good=true;for(unsigned j=0;j<=n;++j)if(!count[j])good=false;else sum[j]/=count[j];
      if(good&&sum[0]>1.25f*sum[1]&&(n==1||(sum[2]>1.25f*sum[1]&&sum[2]>1.25f*sum[3]&&sum[0]>1.25f*sum[3])))++support;
      ++cycles;}
    if(cycles<3||support*4<cycles*3)return;
    result.phase.kind=n==1?BreathActiveQuiet:BreathTwoLobes;
    result.phase.support=uint8_t(100u*support/cycles);
    for(unsigned i=0;i<=n;++i)result.phase.ms[i]=uint16_t(100.f*period*runs[i]/bins+.5f);
  }
  // Fold energy by estimated period. Only report two recurring peak spacings
  // when both peaks are distinct and the intervening trough is pronounced.
  // They are NOT identified as S1/S2 or systolic/diastolic durations.
  void pairIntervals(float period){
    unsigned bins=unsigned(period+.5f);if(bins<15||bins>100)return;
    float phase[100]={};if(!fold(period,phase,bins))return;
    float avg=0;for(unsigned i=0;i<bins;++i)avg+=phase[i];avg/=bins;
    unsigned a=0;for(unsigned i=1;i<bins;++i)if(phase[i]>phase[a])a=i;
    unsigned b=a;float peak=0;unsigned minGap=std::max(5u,bins/7);
    for(unsigned i=0;i<bins;++i){unsigned d=(i+bins-a)%bins;if(d<minGap||bins-d<minGap)continue;
      if(phase[i]>peak&&phase[i]>=phase[(i+bins-1)%bins]&&phase[i]>=phase[(i+1)%bins]){peak=phase[i];b=i;}}
    if(b==a||peak<avg*1.7f||peak<phase[a]*.35f)return;
    unsigned d=(b+bins-a)%bins;float trough1=peak,trough2=peak;
    for(unsigned i=1;i<d;++i)trough1=std::min(trough1,phase[(a+i)%bins]);
    for(unsigned i=d+1;i<bins;++i)trough2=std::min(trough2,phase[(a+i)%bins]);
    if(std::max(trough1,trough2)>peak*.55f)return;
    // Require both candidate peaks in at least 75% of complete cycles.
    unsigned cycles=0,supported=0;
    for(float start=0;start+period<=used;start+=period){
      float pa=0,pb=0;
      for(unsigned i=unsigned(ceilf(start));i<unsigned(ceilf(start+period))&&i<used;++i){
        unsigned k=unsigned((i-start)*bins/period);if(k>=bins)k=bins-1;
        unsigned da=(k+bins-a)%bins,db=(k+bins-b)%bins;
        if(std::min(da,bins-da)<=2)pa=std::max(pa,sample(i));
        if(std::min(db,bins-db)<=2)pb=std::max(pb,sample(i));
      }
      ++cycles;if(pa>=phase[a]*.5f&&pb>=peak*.5f)++supported;
    }
    if(cycles<4||supported*4<cycles*3)return;
    unsigned shortBins=std::min(d,bins-d);
    // Near-equal spacings are ambiguous; omit rather than assign phase.
    if(bins-2*shortBins<3)return;
    result.shortIntervalMs=unsigned(20.f*period*shortBins/bins+.5f);
    result.longIntervalMs=unsigned(20.f*period*(bins-shortBins)/bins+.5f);
    // A deliberately conservative duration prior: the first sound candidate
    // precedes the shorter peak gap. Never claim verified S1/S2 identity.
    if(result.shortIntervalMs<140||result.shortIntervalMs>400||result.longIntervalMs<result.shortIntervalMs+60)return;
    if(d>bins-d)std::swap(a,b);
    auto width=[&](unsigned p,unsigned& left,unsigned& right){
      left=right=0;float threshold=phase[p]*.5f;
      while(left<5&&phase[(p+bins-left-1)%bins]>=threshold)++left;
      while(right<5&&phase[(p+right+1)%bins]>=threshold)++right;
      return left+right+1;
    };
    unsigned al,ar,bl,br;unsigned wa=width(a,al,ar),wb=width(b,bl,br);
    if(wa>9||wb>9)return;
    unsigned first=(a+bins-al)%bins,second=(b+bins-bl)%bins,gap=(second+bins-first)%bins;
    if(gap<=wa||bins-gap<=wb)return;
    result.phase.kind=CardiacCandidate;result.phase.support=uint8_t(100u*supported/cycles);
    const unsigned durations[]={wa,gap-wa,wb,bins-gap-wb};
    for(unsigned i=0;i<4;++i)result.phase.ms[i]=uint16_t(20.f*period*durations[i]/bins+.5f);
  }
  void resetData(uint32_t token,Status status=Waiting){epoch=token;used=pos=sub=0;subSum=0;next=lastAt=0;seen=false;elapsed=events=active=quiet=0;floor=0;inEvent=false;eventFrames=eventDurationFrames=0;for(auto& b:eventBins)b=0;result=Result{};result.status=status;pulmonaryFloor=0;pulmonaryWarm=0;clearDetection();}
public:
  void reset(uint32_t token,Status status=Waiting){quality.reset();resetData(token,status);if(status==Invalid)quality.push(Gap);}
  void ingest(const Frame& f){
    if(f.epoch!=epoch)return;
    if(seen&&f.index!=next){resetData(epoch,Invalid);quality.push(Gap);}
    if(!f.valid){resetData(epoch,Invalid);quality.push(f.fault);seen=true;next=f.index+1;lastAt=f.at;return;}
    quality.push(f.artifact?Interference:f.energy<3.f?Weak:Usable);
    seen=true;next=f.index+1;lastAt=f.at;
    if(f.artifact){++result.artifactFrames;result.status=Invalid;result.rate=0;result.periodicity=0;
      used=pos=sub=0;subSum=0;result.shortIntervalMs=result.longIntervalMs=0;result.phase=Phase{};inEvent=false;active=quiet=0;clearDetection();return;}
    if(mode()==Bowel){bowel(f.energy);return;}
    if(mode()==Off||mode()==Wideband)return;
    ++elapsed;result.seconds=elapsed/FrameHz;
    if(mode()!=Pulmonary)append(f.energy);
    else {pulmonary(f);subSum+=f.energy;if(++sub==5){append(subSum/5);sub=0;subSum=0;}}
    if(used<window())result.status=Waiting;
  }
  // Run outside capture task at most once a second. Normalized, mean-centered
  // correlation; prefer shortest strong local maximum to reduce octave errors.
  void evaluate(){
    if((mode()!=Cardiac&&mode()!=Pulmonary&&mode()!=Vascular)||used<window())return;
    unsigned n=window(),hz=mode()==Pulmonary?10:50,lo=mode()==Pulmonary?12:15,hi=100;
    float mean=0;for(unsigned i=0;i<n;++i)mean+=sample(i);mean/=n;
    float variance=0;for(unsigned i=0;i<n;++i){float v=sample(i)-mean;variance+=v*v;}variance/=n;
    result.status=Uncertain;result.rate=0;result.periodicity=0;result.shortIntervalMs=result.longIntervalMs=0;result.phase=Phase{};
    if(mean<3||variance<4||variance<mean*mean*.015f)return;
    float corr[102]={};float best=0;
    for(unsigned lag=lo-1;lag<=hi+1;++lag){float xy=0,xx=0,yy=0;
      for(unsigned i=lag;i<n;++i){float a=sample(i)-mean,b=sample(i-lag)-mean;xy+=a*b;xx+=a*a;yy+=b*b;}
      corr[lag]=(xx>0&&yy>0)?xy/sqrtf(xx*yy):0;
      if(lag>=lo&&lag<=hi&&corr[lag]>best)best=corr[lag];}
    if(best<.55f)return;
    for(unsigned lag=lo;lag<=hi;++lag){if(corr[lag]>=best*.94f&&corr[lag]>=corr[lag-1]&&corr[lag]>=corr[lag+1]){
      float d=corr[lag-1]-2*corr[lag]+corr[lag+1];float delta=d<-.00001f?.5f*(corr[lag-1]-corr[lag+1])/d:0;
      delta=std::max(-.5f,std::min(.5f,delta));result.rate=unsigned(60.f*hz/(lag+delta)+.5f);
      result.periodicity=corr[lag];result.status=Estimate;
      if(mode()==Cardiac)pairIntervals(lag+delta);
      if(mode()==Pulmonary)breathPhases(lag+delta);
      return;}}
  }
  void expire(uint32_t now){if(seen&&int32_t(now-lastAt)>500){resetData(epoch,Invalid);quality.reset();quality.push(Stale);}}
  Result get()const{Result r=result;r.quality=quality.get();r.coverage=quality.coverage();return r;}
};
}
