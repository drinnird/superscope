#include "acoustic_analysis.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace ssanalysis;
constexpr float Pi=3.14159265358979323846f;
struct Rig {
  FrameQueue q;Extractor ex;Engine eng;uint32_t token;unsigned long long samples=0;uint32_t rng=19;
  explicit Rig(Mode m):token(8u|m){eng.reset(token);}
  float noise(){rng=rng*1664525u+1013904223u;return float(int((rng>>16)&65535)-32768)/32768;}
  template<class F> void run(unsigned secs,F fn){int16_t b[256];unsigned long long end=samples+secs*ssmic::Rate;
    while(samples<end){unsigned n=unsigned(std::min<unsigned long long>(256,end-samples));for(unsigned i=0;i<n;++i){float t=float(double(samples+i)/ssmic::Rate);b[i]=int16_t(fn(t));}
      samples+=n;ex.feed(b,n,token,uint32_t(samples*1000/ssmic::Rate),q);Frame f;while(q.pop(f))eng.ingest(f);
    }eng.evaluate();}
};
int main(){
  for(unsigned bpm:{48u,72u,120u,150u}){
    Rig r(Cardiac);r.run(14,[&](float t){float p=fmodf(t,60.f/bpm);float a=expf(-powf((p-.07f)/.025f,2))+.65f*expf(-powf((p-.25f)/.025f,2));return 2100*a*sinf(2*Pi*95*t)+30*r.noise();});auto a=r.eng.get();printf("cardiac input %u estimate %u score %.3f\n",bpm,a.rate,a.periodicity);assert(a.status==Estimate&&abs(int(a.rate)-int(bpm))<=2);
    r.eng.expire(uint32_t(r.samples*1000/ssmic::Rate)+501);assert(r.eng.get().status==Invalid&&r.eng.get().rate==0);
  }
  for(unsigned rpm:{10u,18u,30u}){Rig r(Pulmonary);r.run(31,[&](float t){float a=.1f+.9f*powf(.5f+.5f*cosf(2*Pi*t*rpm/60),2);return 1800*a*r.noise();});auto a=r.eng.get();printf("pulmonary input %u estimate %u score %.3f\n",rpm,a.rate,a.periodicity);assert(a.status==Estimate&&abs(int(a.rate)-int(rpm))<=1);}
  {Rig r(Bowel);r.run(12,[&](float t){bool b=(t>3&&t<3.16f)||(t>5&&t<5.14f)||(t>9&&t<9.24f);return (b?1600:20)*r.noise();});auto a=r.eng.get();printf("bowel injected 3 candidates %u observation %u s\n",a.events,a.seconds);assert(a.status==Candidates&&a.events==3&&a.seconds==12);}
  {Rig r(Vascular);r.run(14,[&](float t){float a=expf(-powf((fmodf(t,.8f)-.16f)/.035f,2));return 2200*a*sinf(2*Pi*180*t)+20*r.noise();});auto a=r.eng.get();assert(a.status==Estimate&&abs(int(a.rate)-75)<=2);printf("vascular input 75 estimate %u\n",a.rate);}
  {Rig r(Cardiac);r.run(14,[&](float t){float p=fmodf(t,.8f);float a=expf(-powf((p-.07f)/.025f,2))+.65f*expf(-powf((p-.29f)/.025f,2));return 2100*a*sinf(2*Pi*95*t)+20*r.noise();});auto a=r.eng.get();printf("cardiac candidate peak gaps %u/%u ms\n",a.shortIntervalMs,a.longIntervalMs);assert(a.shortIntervalMs>=180&&a.shortIntervalMs<=260&&a.longIntervalMs>=530&&a.longIntervalMs<=620);
    assert(a.phase.kind==CardiacCandidate&&a.phase.support>=75&&a.quality==Usable);
    unsigned total=0;for(auto ms:a.phase.ms){assert(ms);total+=ms;}assert(total>=780&&total<=820);
    printf("cardiac four phase template %u/%u/%u/%u ms, support %u%%\n",a.phase.ms[0],a.phase.ms[1],a.phase.ms[2],a.phase.ms[3],a.phase.support);}
  {Engine e;e.reset(10);Frame f;f.epoch=10;f.valid=true;for(unsigned i=0;i<3200;++i){f.index=i;f.at=i*20;f.energy=(i==110||i==111||i==3100||i==3101)?200:10;e.ingest(f);}auto a=e.get();assert(a.events==2&&a.rollingSeconds==60&&a.rollingEvents==1&&a.meanEventMs==40);}
  {Rig r(Pulmonary);r.run(7,[&](float t){float y=30*r.noise();if((t>3&&t<3.45f)||(t>5&&t<5.3f))y+=1800*sinf(2*Pi*650*t);return y;});auto a=r.eng.get();printf("pulmonary sustained tones %u transients %u\n",a.tonalEvents,a.transientEvents);assert(a.tonalEvents==2&&a.transientEvents==0);}
  {Rig r(Pulmonary);r.run(6,[&](float t){float y=30*r.noise();if((t>3.005f&&t<3.010f)||(t>4.005f&&t<4.010f))y+=2400*r.noise();return y;});auto a=r.eng.get();printf("pulmonary transient candidates %u tones %u\n",a.transientEvents,a.tonalEvents);assert(a.transientEvents==2&&a.tonalEvents==0);}
  {Rig r(Pulmonary);r.run(8,[&](float t){return 400*r.noise()+(t>3&&t<3.04f?1800*sinf(2*Pi*650*t):0);});auto a=r.eng.get();assert(a.tonalEvents==0);}
  {Rig r(Bowel);r.run(6,[&](float t){return 20*r.noise()+(t>3&&t<4?5000*sinf(2*Pi*10*t):0);});auto a=r.eng.get();printf("bowel out-of-band artifact frames %u events %u\n",a.artifactFrames,a.events);assert(a.artifactFrames>20&&a.events==0);}
  {Engine e;e.reset(9);Frame f;f.epoch=9;f.valid=true;f.energy=10;for(unsigned i=0;i<100;++i){f.index=i;e.ingest(f);}f.energy=100;f.tonalHz=600;for(unsigned i=100;i<104;++i){f.index=i;e.ingest(f);}f.index=104;f.artifact=true;e.ingest(f);f.artifact=false;for(unsigned i=105;i<109;++i){f.index=i;e.ingest(f);}assert(e.get().tonalEvents==0&&e.get().artifactFrames==1);}
  {Rig r(Cardiac);r.run(14,[](float){return 0;});assert(r.eng.get().status==Invalid&&r.eng.get().rate==0);}
  {Rig r(Pulmonary);r.run(31,[&](float){return 400*r.noise();});assert(r.eng.get().status==Uncertain);}
  {Rig r(Cardiac);r.run(14,[](float t){return 800*sinf(2*Pi*100*t);});assert(r.eng.get().status==Uncertain);}
  {Rig r(Bowel);r.run(4,[&](float){return 30*r.noise();});r.run(1,[](float){return 32767;});assert(r.eng.get().status==Invalid&&r.eng.get().events==0);}
  {Engine e;e.reset(8);Frame f;f.epoch=8;f.index=5;f.valid=true;f.energy=20;f.at=10;e.ingest(f);f.index=7;e.ingest(f);assert(e.get().rate==0);e.reset(9);e.ingest(f);assert(e.get().seconds==0);}
  {FrameQueue q;Frame f;for(unsigned i=0;i<63;++i){f.index=i;assert(q.push(f));}assert(!q.push(f));for(unsigned i=0;i<63;++i){assert(q.pop(f));assert(f.index==i);}assert(!q.pop(f));}
  {Rig r(Pulmonary);r.run(31,[&](float t){float a=.1f+.9f*powf(.5f+.5f*cosf(2*Pi*t/4),2);return 1800*a*r.noise();});auto a=r.eng.get();assert(a.phase.kind==BreathActiveQuiet&&a.phase.support>=75&&a.rate==15);printf("breath active/quiet %u/%u ms (direction unknown)\n",a.phase.ms[0],a.phase.ms[1]);}
  {Engine e;e.reset(9);Frame f;f.epoch=9;f.valid=true;for(unsigned i=0;i<1600;++i){f.index=i;f.at=i*20;unsigned k=i%200;f.energy=k<50?100:k>=90&&k<125?65:10;e.ingest(f);}e.evaluate();auto a=e.get();assert(a.rate==15&&a.phase.kind==BreathTwoLobes&&a.phase.support>=75);printf("breath two acoustic lobes %u/%u/%u/%u ms\n",a.phase.ms[0],a.phase.ms[1],a.phase.ms[2],a.phase.ms[3]);}
  {Engine e;e.reset(8);Frame f;f.epoch=8;f.valid=true;for(unsigned i=0;i<700;++i){f.index=i;f.at=i*20;f.energy=(i%40==0||i%40==20)?100:8;e.ingest(f);}e.evaluate();assert(e.get().phase.kind==NoPhase);}
  {Engine e;e.reset(12);Frame f;f.epoch=12;f.valid=true;f.energy=1;for(unsigned i=0;i<50;++i){f.index=i;f.at=i*20;e.ingest(f);}assert(e.get().quality==Weak&&e.get().coverage==100);f.valid=false;f.fault=Clipped;f.index=50;f.at=1000;e.ingest(f);assert(e.get().quality==Clipped&&e.get().coverage==98);f.valid=true;f.energy=20;for(unsigned i=51;i<=100;++i){f.index=i;f.at=i*20;e.ingest(f);}assert(e.get().quality==Usable&&e.get().coverage==100);f.index=102;f.at=2040;e.ingest(f);assert(e.get().quality==Gap);e.expire(2541);assert(e.get().quality==Stale&&e.get().phase.kind==NoPhase);}
  {Rig r(Cardiac);r.run(1,[](float){return 32767;});assert(r.eng.get().quality==Clipped);r.run(1,[](float){return 0;});assert(r.eng.get().quality==Constant);}
  {Rig r(Cardiac);r.run(3,[&](float t){return 11000+100*r.noise()+100*sinf(2*Pi*95*t);});assert(r.eng.get().quality==Interference&&r.eng.get().rate==0);}
  {Rig r(Wideband);r.run(2,[](float t){return 1000*sinf(2*Pi*600*t);});assert(r.eng.get().quality==Usable&&r.eng.get().rate==0);}
  printf("analysis state sizes: extractor=%zu, queue=%zu, engine=%zu bytes\n",sizeof(Extractor),sizeof(FrameQueue),sizeof(Engine));
  puts("acoustic analysis tests passed (synthetic PCM, not clinical validation)");
}
