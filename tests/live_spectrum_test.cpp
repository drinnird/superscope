#include "live_spectrum.h"
#include <cassert>
#include <iostream>
using namespace ssspectrum;
int main(){FFT fft;int16_t in[N]{};auto r=fft.analyze(in,4000);assert(!r.varying&&r.peakHz==0);for(auto& v:in)v=1000;r=fft.analyze(in,4000);assert(!r.varying);for(unsigned i=0;i<N;++i)in[i]=int16_t(16384*sinf(2*Pi*23*i/N));r=fft.analyze(in,4000);assert(r.varying&&!r.clipped);assert(r.peakHz==991);float best=-99;for(float db:r.db)best=std::max(best,db);assert(fabsf(best+6.0206f)<.1f);for(unsigned i=0;i<N;++i)in[i]=int16_t(8192*sinf(2*Pi*23*i/N));r=fft.analyze(in,4000);best=-99;for(float db:r.db)best=std::max(best,db);assert(fabsf(best+12.0412f)<.1f);in[0]=32767;r=fft.analyze(in,4000);assert(r.clipped);r=fft.analyze(in,0);assert(!r.varying);std::cout<<"PASS: spectrum DC rejection, 991 Hz bin, dBFS amplitude, clipping and bounds\n";}
