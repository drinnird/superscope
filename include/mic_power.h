#pragma once
#include <cstddef>
#include <cstdint>
namespace ssmicpower {
constexpr uint32_t SleepSettleMs=10, StartupDiscardMs=100;
// Conservative sample-count warm-up also discards data already in DMA.
class Warmup {
  size_t remaining;
public:
  explicit Warmup(unsigned rate):remaining((uint64_t(rate)*StartupDiscardMs+999)/1000){}
  bool ready() const {return remaining==0;}
  // Discard entire final block as well: no partly stabilized samples escape.
  bool discard(size_t validSamples){if(!remaining)return false;remaining=validSamples>=remaining?0:remaining-validSamples;return true;}
};
// Keep clock low even if I2S is disabled, without driving the mic data pin.
// Platform adapter supplies checked GPIO/RTC operations. Do not hold other pads.
template<class IO> bool idle(IO& io){
  bool ok=io.releaseClockHold();
  ok=io.clockDigitalLow()&&ok;
  ok=io.dataFloatingInput()&&ok;
  return ok;
}
template<class IO> bool sleep(IO& io){
  bool ok=io.dataFloatingInput();
  ok=io.clockRtcLow()&&ok;
  if(ok)ok=io.holdClock();
  io.waitMs(SleepSettleMs);
  return ok;
}
}
