#include "mic_power.h"
#include <cassert>
#include <string>
#include <iostream>
struct IO {std::string calls;bool fail=false;bool releaseClockHold(){calls+='R';return !fail;}bool clockDigitalLow(){calls+='L';return true;}bool dataFloatingInput(){calls+='D';return true;}bool clockRtcLow(){calls+='C';return !fail;}bool holdClock(){calls+='H';return true;}void waitMs(unsigned n){assert(n==10);calls+='W';}};
int main(){IO io;assert(ssmicpower::idle(io));assert(io.calls=="RLD");io.calls.clear();assert(ssmicpower::sleep(io));assert(io.calls=="DCHW");io.calls.clear();io.fail=true;assert(!ssmicpower::sleep(io));assert(io.calls=="DCW");io.calls.clear();assert(!ssmicpower::idle(io));assert(io.calls=="RLD");ssmicpower::Warmup w(44100);for(int i=0;i<17;i++){assert(w.discard(256));assert(!w.ready());}assert(w.discard(256));assert(w.ready());assert(!w.discard(256));ssmicpower::Warmup partial(1000);assert(partial.discard(0));assert(!partial.ready());assert(partial.discard(99));assert(!partial.ready());assert(partial.discard(1));assert(partial.ready());std::cout<<"mic power sequencing and warm-up tests passed\n";}
