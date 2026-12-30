// Host-only PCM replay. Identical extractor/engine to the firmware; no hardware mocks.
#include "acoustic_analysis.h"
#include <cstdio>
#include <cstring>
int main(int argc,char** argv){
  if(argc!=2){std::fprintf(stderr,"usage: analysis_replay cardiac|pulmonary|bowel|vascular < pcm_s16le\n");return 2;}
  const char* names[]={"cardiac","pulmonary","bowel","vascular"};unsigned mode=0;
  while(mode<4&&std::strcmp(argv[1],names[mode]))++mode;
  if(mode==4)return 2;
  ssanalysis::Extractor ex;ssanalysis::FrameQueue q;ssanalysis::Engine e;
  const uint32_t token=8u|mode;e.reset(token);
  uint8_t bytes[ssmic::BlockSamples*2];int16_t pcm[ssmic::BlockSamples];uint64_t samples=0,report=ssmic::Rate;
  std::puts("seconds,status,rate,events,observation_seconds,periodicity,rolling_events,rolling_seconds,mean_event_ms,short_interval_ms,long_interval_ms,tonal_events,transient_events,artifact_frames,quality,coverage,phase_kind,phase_0_ms,phase_1_ms,phase_2_ms,phase_3_ms,phase_support");
  while(size_t n=std::fread(bytes,1,sizeof(bytes),stdin)){
    if(n%2){std::fprintf(stderr,"truncated PCM sample\n");return 2;}
    for(size_t i=0;i<n/2;++i){unsigned u=unsigned(bytes[2*i])|(unsigned(bytes[2*i+1])<<8);pcm[i]=int16_t(u>=32768?int(u)-65536:int(u));}
    // Split blocks at exact one-second report boundaries, matching firmware cadence.
    for(unsigned off=0;off<n/2;){unsigned len=unsigned(std::min<uint64_t>(n/2-off,report-samples));samples+=len;
      if(!ex.feed(pcm+off,len,token,uint32_t(samples*1000/ssmic::Rate),q))return 3;
      off+=len;ssanalysis::Frame f;while(q.pop(f))e.ingest(f);
      if(samples==report){e.evaluate();auto r=e.get();std::printf("%llu,%u,%u,%u,%u,%.5f,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",static_cast<unsigned long long>(report/ssmic::Rate),unsigned(r.status),r.rate,r.events,r.seconds,r.periodicity,r.rollingEvents,r.rollingSeconds,r.meanEventMs,r.shortIntervalMs,r.longIntervalMs,r.tonalEvents,r.transientEvents,r.artifactFrames,unsigned(r.quality),r.coverage,unsigned(r.phase.kind),unsigned(r.phase.ms[0]),unsigned(r.phase.ms[1]),unsigned(r.phase.ms[2]),unsigned(r.phase.ms[3]),unsigned(r.phase.support));report+=ssmic::Rate;}
    }
  }
  return std::ferror(stdin)?2:0;
}
