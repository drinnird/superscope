#pragma once
// Portable, fixed-size Hann-windowed radix-2 spectrum. No heap or external DSP dependency.
// Coarse visualization only; not a calibrated acoustic measurement or rate estimator.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace ssspectrum {
constexpr unsigned N=1024, Rate=44100, Bands=32, DefaultBands=12;
constexpr float Pi=3.14159265358979323846f;
struct Result {float db[Bands]{};unsigned peakHz=0,bands=DefaultBands;bool varying=false,clipped=false;};
class FFT {
  float real[N]{},imag[N]{};
public:
  Result analyze(const int16_t* samples,unsigned topHz,unsigned bands=DefaultBands){
    Result result;for(auto& db:result.db)db=-99.f;
    if(!samples||topHz<200||topHz>8000||!bands||bands>Bands)return result;
    result.bands=bands;
    int lo=samples[0],hi=lo;int32_t sum=0;
    for(unsigned i=0;i<N;++i){int v=samples[i];lo=std::min(lo,v);hi=std::max(hi,v);sum+=v;if(v>32000||v< -32000)result.clipped=true;}
    result.varying=lo!=hi;if(!result.varying)return result;
    const float mean=float(sum)/N;float windowSum=0;
    for(unsigned i=0,j=0;i<N;++i){const float w=.5f-.5f*cosf(2*Pi*i/(N-1));windowSum+=w;real[j]=(samples[i]-mean)*w/32768.f;imag[j]=0;
      unsigned bit=N>>1;while(bit&&(j&bit)){j^=bit;bit>>=1;}j^=bit;}
    for(unsigned len=2;len<=N;len<<=1){const float angle=-2*Pi/len,wr0=cosf(angle),wi0=sinf(angle);
      for(unsigned i=0;i<N;i+=len){float wr=1,wi=0;for(unsigned j=0;j<len/2;++j){unsigned a=i+j,b=a+len/2;const float tr=wr*real[b]-wi*imag[b],ti=wr*imag[b]+wi*real[b];real[b]=real[a]-tr;imag[b]=imag[a]-ti;real[a]+=tr;imag[a]+=ti;const float next=wr*wr0-wi*wi0;wi=wr*wi0+wi*wr0;wr=next;}}}
    // Compare squared magnitudes before converting only each band maximum to dB.
    // All products fit 32 bits for the fixed 1024-point transform and 8 kHz cap.
    float best=0,power[Bands]{};
    for(unsigned k=1;k<N/2&&k*Rate<=topHz*N;++k){
      const float magnitudeSquared=real[k]*real[k]+imag[k]*imag[k];
      if(magnitudeSquared>best){best=magnitudeSquared;result.peakHz=(k*Rate+N/2)/N;}
      const unsigned band=std::min(bands-1,k*Rate*bands/(N*topHz));
      power[band]=std::max(power[band],magnitudeSquared);
    }
    for(unsigned band=0;band<bands;++band){
      const float a=2*sqrtf(power[band])/windowSum;
      result.db[band]=std::max(-99.f,20*log10f(std::max(a,.000011f)));
    }
    return result;
  }
};
}
