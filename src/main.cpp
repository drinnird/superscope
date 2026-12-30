#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Preferences.h>
#include <driver/i2s.h>
#include <esp_bt.h>
#include <esp32-hal-bt.h> // Link Arduino BT HAL to retain controller memory before setup.
#include <esp_wifi.h>
#include <esp_netif.h>
#include <esp_event.h>
#include <esp_err.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#include "mic_power.h"
#include <esp_heap_caps.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <esp_avrc_api.h>
#include "native_volume.h"
#include <freertos/stream_buffer.h>
#include <freertos/queue.h>
#include <atomic>
#include <vector>
#include <utility>
#include <new>
#include "config.h"
#include "logic.h"
#include "settings_backend.h"
#include "settings_store.h"
#include "mic_pipeline.h"
#include "acoustic_analysis.h"
#include "live_spectrum.h"
#include "bt_peers.h"
#include "bt_wizard.h"
#include "bt_compat.h"
#include "live_visual.h"
#ifdef SUPERSCOPE_MIC_LAB
#ifdef SUPERSCOPE_RECORD_LAB
#include "record_stream.h"
#endif
#endif
#ifdef SUPERSCOPE_COMPANION_LAB
#include "companion_usb_lab.h"
#ifdef SUPERSCOPE_SPP_LAB
#include "companion_spp_lab.h"
ssapi::SppLab sppLab;
#endif
#endif

// This firmware is a bench prototype, NOT a clinical instrument.
// Wi-Fi driver initialized in NULL mode, never started. Classic BT only.
TFT_eSPI lcd;
Preferences prefs;
constexpr uint16_t BG=0x08A3, PANEL=0x1948, DIM=0x8C71, WHITE=0xFFFF;
const uint16_t ACCENTS[]={0xF410,0x65DF,0xFE08,0xBD5F,0x6E96};
Settings s;
SettingsStore settingsStore;
sscontrol::Backend companionSettings;
// Legacy peer keys remain the last successful A2DP target for rollback.
uint8_t saved[6]={}; String savedName; bool hasSaved=false;
ssbt::Catalog savedPeers;
bool reconnectPaused=false;
// Compatibility options are local-only; defaults preserve the verified path.
bool compatNoAvrc=false,compatCompare=false,compatPortableCod=false;
bool portableCodRequested=false;
bool sdpArmed=false,sdpPending=false,sdpTimedOut=false,sdpResult=false;
uint32_t sdpAt=0;uint8_t sdpPeer[6]={};

void persistPeers(){if(prefs.putBytes("peers1",&savedPeers,sizeof(savedPeers))!=sizeof(savedPeers))Serial.println("[BT] peer list save failed");}
void pauseReconnect(bool pause){if(reconnectPaused==pause)return;reconnectPaused=pause;if(!prefs.putBool("btpause",pause))Serial.println("[BT] pause save failed");}
void rememberPeer(const uint8_t* addr,const String& name){
  int i=savedPeers.find(addr);if(i>=0&&name==savedPeers.peers[i].name)return;
  if(savedPeers.upsert(addr,name.c_str()))persistPeers();else Serial.println("[BT] saved list full");
}
uint32_t saveAt=0;
IdlePower powerTimer;
bool sleeping=false, wakeGuard=false, wokeFromSleep=false;
uint32_t wakeReleaseAt=0, shutdownAt=0;
int shutdownPhase=0;
void startPowerWarning();
bool dirty=true, muted=DEFAULT_USER_MUTE, buttonsResetRequested=false;
void saveNow(){
  const bool ok=settingsStore.save(prefs,s);
  if(!ok)Serial.println("[NVS] settings save incomplete; retry scheduled");
  saveAt=ok?0:millis()+1500;
}
void changed(){saveAt=millis()+1500;dirty=true;}
void load(){
  muted=DEFAULT_USER_MUTE; // session only, never restored from NVS
  s.volumePopup=prefs.getBool("volpopup",true);
  s.visualResolution=constrain(prefs.getInt("visres",1),0,2);
  s.bt=prefs.getBool("bt",true);s.reconnect=prefs.getBool("reconn",true);s.scanBoot=prefs.getBool("scanboot",true);
  s.chime=prefs.getBool("chime",true);s.reconnectChime=prefs.getBool("rechime",true);
  s.allDevices=prefs.getBool("all",true);s.demo=prefs.getBool("demo",true);s.mic=prefs.getBool("mic",MIC_ENABLED_DEFAULT);
  s.wide=prefs.getBool("wide",false);s.reverse=prefs.getBool("reverse",false);s.inverted=prefs.getBool("invert",false);
  s.scanSec=constrain(prefs.getInt("scansec",30),15,60);s.retries=constrain(prefs.getInt("retryv2",0),0,10);
  s.autoOff=prefs.getBool("autooff",true);s.powerBeeps=prefs.getBool("pwbeep",true);s.wakeReconnect=prefs.getBool("wakereconn",true);s.idleMinutes=constrain(prefs.getInt("idlemin",5),1,10);
  s.brightness=constrain(prefs.getInt("bright",70),10,100);s.mode=constrain(prefs.getInt("mode",0),0,4);
  s.ceiling=constrain(prefs.getInt("ceiling",24),0,60);
  s.volume=constrain(prefs.getInt("volpct",20),0,100);s.notification=constrain(prefs.getInt("notifpct",30),0,50);
  s.volumeMethod=constrain(prefs.getInt("volmethod",0),0,2);s.volumeCurve=constrain(prefs.getInt("volcurve",0),0,1);
  if(prefs.isKey("gain")&&prefs.getBytesLength("gain")==sizeof(s.gain))prefs.getBytes("gain",s.gain,sizeof(s.gain));
  if(prefs.isKey("low")&&prefs.getBytesLength("low")==sizeof(s.low))prefs.getBytes("low",s.low,sizeof(s.low));
  if(prefs.isKey("high")&&prefs.getBytesLength("high")==sizeof(s.high))prefs.getBytes("high",s.high,sizeof(s.high));
  for(int i=0;i<MODE_COUNT;i++){
    s.gain[i]=constrain(s.gain[i],0,s.ceiling); // retain manual setting; output ramps on stream start
    s.low[i]=constrain(s.low[i],10,150);s.high[i]=constrain(s.high[i],200,8000);
  }
  hasSaved=prefs.isKey("peer")&&prefs.getBytesLength("peer")==6;
  if(hasSaved)prefs.getBytes("peer",saved,6);
  savedName=prefs.isKey("peername")?prefs.getString("peername",""):String();
  reconnectPaused=prefs.getBool("btpause",false);
  compatNoAvrc=prefs.getBool("btnoavrc",false);compatCompare=prefs.getBool("btcompare",false);
  compatPortableCod=prefs.getBool("btportcod",false);
#ifdef SUPERSCOPE_SPP_LAB
  // The SPP lab has its own security gate; do not mix experimental settings.
  compatNoAvrc=false;compatCompare=false;compatPortableCod=false;
#endif
  if(prefs.isKey("peers1")&&prefs.getBytesLength("peers1")==sizeof(savedPeers)){
    if(prefs.getBytes("peers1",&savedPeers,sizeof(savedPeers))!=sizeof(savedPeers)||!savedPeers.valid())savedPeers=ssbt::Catalog{};
  }
  if(hasSaved&&ssbt::validAddress(saved))rememberPeer(saved,savedName);else hasSaved=false;
}
void eraseRemembered(const uint8_t* addr){
  if(hasSaved&&ssbt::same(saved,addr)){hasSaved=false;memset(saved,0,6);savedName="";prefs.remove("peer");prefs.remove("peername");}
  if(savedPeers.erase(addr))persistPeers();
}

// Audio acquisition and DSP. A2DP always receives 44.1 kHz signed 16-bit stereo.
// A disabled microphone never starts I2S. Output is silence except explicit test audio/chimes.
StreamBufferHandle_t audioBuf=nullptr;
std::atomic<bool> micReady{false};
bool micInstalled=false; // main task owns I2S lifecycle in every build
std::atomic<bool> micRunning{false}, streamActive{false}, audioMuted{true}, flushAudio{true};
std::atomic<int> cfgNotification{30},inputDb{-99};
std::atomic<uint32_t> underflows{0},overflows{0},clipCount{0},limiterCount{0};
uint32_t limiterLast=0,limiterAt=0;bool limiterRecent=false;
std::atomic<int> micError{0};
std::atomic<uint32_t> chimeRequest{0};
std::atomic<bool> audioTestEnabled{false}; // session only; not saved in NVS
std::atomic<bool> warningEnabled{false}, stopMicRequested{false};
std::atomic<uint32_t> warningRequest{0};
std::atomic<int> playbackTarget{-1}; // -1: silent negotiation, otherwise effective digital percent
std::atomic<int> playbackCurve{0};
std::atomic<int> playbackAlertTarget{0};
ListeningLevel listeningLevel, alertLevel; // owned by A2DP callback
AudioTestLoop audioTest; // exclusively owned by the A2DP callback
// Callback owns its playback cursor; control thread only requests a new chime.
uint32_t chimeSeen=0; unsigned chimeFrame=0; bool chimePlaying=false;
portMUX_TYPE samplesMux=portMUX_INITIALIZER_UNLOCKED;
ssvisual::WaveHistory liveWave; // protected by samplesMux
std::atomic<uint32_t> visualToken{ssvisual::Off};
ssvisual::SpectrumMailbox spectrumMailbox;
static_assert(SAMPLE_RATE==ssmic::Rate,"Mic pipeline and A2DP rate must agree");
std::atomic<uint32_t> micProfile{ssmic::pack({20,800,0})};
QueueHandle_t micEvents=nullptr;
// Only the capture task writes features; main loop owns all estimates and UI.
ssanalysis::FrameQueue analysisQueue;
ssanalysis::Engine analysisEngine;
ssvisual::BreathHistory breathHistory;
std::atomic<uint32_t> analysisToken{ssanalysis::Off};
std::atomic<uint32_t> analysisFaults{0};
void serviceAnalysis(uint32_t now){
  static uint32_t token=ssanalysis::Off,checkedFaults=0,lastEval=0,lastLog=0,evalUs=0;
  unsigned mode=(s.mic&&micReady&&!s.demo&&!audioTestEnabled&&!sleeping&&!powerTimer.warning&&s.mode<5)?unsigned(s.mode):unsigned(ssanalysis::Off);
  uint32_t faults=analysisFaults.load();
  if(mode!=(token&7u)||faults!=checkedFaults){token=((token+8u)&~7u)|mode;analysisToken=token;analysisEngine.reset(token,faults!=checkedFaults?ssanalysis::Invalid:ssanalysis::Waiting);breathHistory.clear(token);checkedFaults=faults;lastEval=now;}
  ssanalysis::Frame f;
  for(unsigned i=0;i<64&&analysisQueue.pop(f);++i){
    analysisEngine.ingest(f);
    if(mode==ssanalysis::Pulmonary&&f.epoch==token)breathHistory.feed(f.epoch,f.index,f.at,f.energy,f.valid&&!f.artifact);
  }
  breathHistory.expire(now);
  analysisEngine.expire(now);
  if(mode!=ssanalysis::Off&&now-lastEval>=1000){lastEval=now;uint32_t start=micros();analysisEngine.evaluate();evalUs=micros()-start;}
  if(mode!=ssanalysis::Off&&now-lastLog>=1000){lastLog=now;auto r=analysisEngine.get();Serial.printf("[ANALYSIS] mode=%u status=%u rate=%u candidates=%u seconds=%u periodicity=%.2f rolling=%u rolling_s=%u mean_event_ms=%u pair_ms=%u/%u tonal=%u transient=%u artifact_frames=%u quality=%u coverage=%u phase=%u phase_ms=%u/%u/%u/%u support=%u eval_us=%lu heap=%u\n",mode,unsigned(r.status),r.rate,r.events,r.seconds,r.periodicity,r.rollingEvents,r.rollingSeconds,r.meanEventMs,r.shortIntervalMs,r.longIntervalMs,r.tonalEvents,r.transientEvents,r.artifactFrames,unsigned(r.quality),r.coverage,unsigned(r.phase.kind),unsigned(r.phase.ms[0]),unsigned(r.phase.ms[1]),unsigned(r.phase.ms[2]),unsigned(r.phase.ms[3]),unsigned(r.phase.support),(unsigned long)evalUs,unsigned(ESP.getFreeHeap()));}
}
// Main-loop-owned FFT scratch: allocate once on first live spectrum use.
static_assert(ssspectrum::Rate==SAMPLE_RATE,"Spectrum sample rate mismatch");
ssspectrum::FFT* spectrumFFT=nullptr;
bool spectrumAllocFailed=false;
ssvisual::Waterfall spectrumHistory;

struct MicWindow {
  uint32_t duration=0,samples=0,zeros=0,clips=0,limited=0,empty=0,errors=0,malformed=0,rxOverflow=0,dmaError=0,queueFull=0;
  int minimum=32767,maximum=-32768,lastError=0,dbfs=-99;
  float sumSquares=0;
  uint32_t processingUs=0,maxProcessingUs=0,blocks=0,stackHwm=0;
};
#ifdef SUPERSCOPE_RECORD_LAB
// Only this separate USB lab build exposes raw PCM. Never enabled by default.
static_assert(ssrec::Rate==ssmic::Rate&&ssrec::BlockSamples==ssmic::BlockSamples,"Recording format mismatch");
ssrec::Queue recordQueue;
portMUX_TYPE recordMux=portMUX_INITIALIZER_UNLOCKED;
std::atomic<uint32_t> recordGeneration{0};
uint32_t recordSession=0,recordSequence=0,recordStarted=0,recordProgress=0;
bool recordWireBusy=false,recordEndPending=false;
char recordLine[ssrec::UsbLineCap];size_t recordLineSize=0;
uint8_t recordFrame[ssrec::MaxFrame];
void recordStop(ssrec::Reason reason){
  portENTER_CRITICAL(&recordMux);recordQueue.stop(reason);recordGeneration=0;portEXIT_CRITICAL(&recordMux);
}
void recordCapture(uint32_t generation,const int16_t* input,size_t count,bool fault){
  if(!generation)return;
  portENTER_CRITICAL(&recordMux);
  if(recordGeneration.load()==generation){if(fault)recordQueue.fault();else recordQueue.push(input,count);}
  portEXIT_CRITICAL(&recordMux);
}
void recordAbort(){
  portENTER_CRITICAL(&recordMux);recordGeneration=0;recordQueue.abandon();portEXIT_CRITICAL(&recordMux);
  recordWireBusy=recordEndPending=false;recordLineSize=0;
}
void recordStart(uint32_t now){
  if(recordWireBusy||!micReady||!micRunning||s.demo||audioTestEnabled||sleeping||powerTimer.warning||wakeGuard){Serial.println("[REC-LAB] start rejected: need live mic, no demo/test/warning, idle recorder");return;}
  uint32_t id=esp_random();if(!id)id=1;if(id==recordSession)id=id==UINT32_MAX?1:id+1;
  const size_t n=ssrec::startFrame(recordFrame,sizeof recordFrame,id);
  recordLineSize=ssrec::usbLine(recordLine,sizeof recordLine,recordFrame,n);if(!recordLineSize)return;
  portENTER_CRITICAL(&recordMux);bool ok=recordQueue.start(id);if(ok)recordGeneration=id;portEXIT_CRITICAL(&recordMux);
  if(!ok){recordLineSize=0;return;}
  recordSession=id;recordSequence=2;recordStarted=recordProgress=now;recordWireBusy=true;recordEndPending=false;
  Serial.println("[REC-LAB] raw recording started (USB bench only, max 30 seconds)");
  dirty=true;
}
void serviceRecordLab(uint32_t now){
  // Only explicit local USB commands. Bounded parser; discard overlong lines.
  static char command[32];static size_t used=0;static bool overflow=false;
  for(unsigned i=0;i<96&&Serial.available();++i){int v=Serial.read();if(v<0)break;if(v=='\r')continue;
    if(v=='\n'){command[used]=0;if(!overflow){if(!strcmp(command,"REC START"))recordStart(now);else if(!strcmp(command,"REC STOP"))recordStop(ssrec::User);}used=0;overflow=false;}
    else if(v>=32&&v<=126&&used+1<sizeof command&&!overflow)command[used++]=char(v);else overflow=true;}
  if(!recordWireBusy)return;
  if(sleeping||powerTimer.warning||wakeGuard)recordStop(ssrec::Power);
  else if(!micRunning||s.demo||audioTestEnabled)recordStop(ssrec::SourceUnavailable);
  else if(uint32_t(now-recordStarted)>=ssrec::MaxSeconds*1000)recordStop(ssrec::Limit);
  // A stalled UART never blocks the capture task. Abort after a bounded interval;
  // no END means the receiver must label the recording incomplete.
  if(uint32_t(now-recordProgress)>=2000){recordAbort();Serial.println("[REC-LAB] aborted: UART TX stalled");dirty=true;return;}
  for(unsigned i=0;i<4&&recordWireBusy;++i){
    if(!recordLineSize){ssrec::Block block;ssrec::EndInfo end;bool haveBlock,haveEnd=false;
      portENTER_CRITICAL(&recordMux);haveBlock=recordQueue.pop(block);if(!haveBlock){haveEnd=recordQueue.finish(end);if(haveEnd)recordGeneration=0;}portEXIT_CRITICAL(&recordMux);
      if(!haveBlock&&!haveEnd)break;
      size_t n=haveBlock?ssrec::audioFrame(recordFrame,sizeof recordFrame,recordSequence++,recordSession,block):ssrec::endFrame(recordFrame,sizeof recordFrame,recordSequence++,end);
      recordEndPending=haveEnd;recordLineSize=ssrec::usbLine(recordLine,sizeof recordLine,recordFrame,n);
      if(!recordLineSize){recordAbort();break;}
    }
    // Buffered UART, one whole line submitted only with space plus guard margin.
    // Target Arduino HAL semantics and actual USB bridge speed need hardware tests.
    if(Serial.availableForWrite()<int(recordLineSize+64))break;
    if(Serial.write(reinterpret_cast<const uint8_t*>(recordLine),recordLineSize)!=recordLineSize){recordAbort();break;}
    recordLineSize=0;recordProgress=now;
    if(recordEndPending){recordWireBusy=recordEndPending=false;dirty=true;Serial.println("[REC-LAB] recording ended");}
  }
}
#endif
portMUX_TYPE micMux=portMUX_INITIALIZER_UNLOCKED;
MicWindow micPublished; uint32_t micWindowSeq=0;
void serviceMicMetrics(){
  static uint32_t seen=0;MicWindow w;uint32_t seq;
  portENTER_CRITICAL(&micMux);seq=micWindowSeq;w=micPublished;portEXIT_CRITICAL(&micMux);
  if(seq==seen)return;seen=seq;
#ifdef SUPERSCOPE_MIC_LAB
  Serial.printf("[MIC %lu] samples=%lu window=%lu ms rate=%lu/s signal=%s min=%d max=%d dBFS=%d clips=%lu limited=%lu empty=%lu readErr=%lu lastErr=%d malformed=%lu rxOvf=%lu dmaErr=%lu evtFull=%lu audioOver=%lu audioUnder=%lu heap=%u\n",
    (unsigned long)millis(),(unsigned long)w.samples,(unsigned long)w.duration,(unsigned long)(w.duration?uint64_t(w.samples)*1000/w.duration:0),ssmic::signalHint(w.samples,w.zeros,w.minimum,w.maximum),w.samples?w.minimum:0,w.samples?w.maximum:0,w.dbfs,(unsigned long)w.clips,(unsigned long)w.limited,(unsigned long)w.empty,(unsigned long)w.errors,w.lastError,(unsigned long)w.malformed,(unsigned long)w.rxOverflow,(unsigned long)w.dmaError,(unsigned long)w.queueFull,(unsigned long)overflows.load(),(unsigned long)underflows.load(),(unsigned)ESP.getFreeHeap());
#else
  Serial.printf("[MIC %lu] samples=%lu window=%lu ms rate=%lu/s dBFS=%d clips=%lu limited=%lu empty=%lu readErr=%lu lastErr=%d malformed=%lu rxOvf=%lu dmaErr=%lu evtFull=%lu audioOver=%lu audioUnder=%lu heap=%u\n",
    (unsigned long)millis(),(unsigned long)w.samples,(unsigned long)w.duration,(unsigned long)(w.duration?uint64_t(w.samples)*1000/w.duration:0),w.dbfs,(unsigned long)w.clips,(unsigned long)w.limited,(unsigned long)w.empty,(unsigned long)w.errors,w.lastError,(unsigned long)w.malformed,(unsigned long)w.rxOverflow,(unsigned long)w.dmaError,(unsigned long)w.queueFull,(unsigned long)overflows.load(),(unsigned long)underflows.load(),(unsigned)ESP.getFreeHeap());
#endif
  Serial.printf("[PERF] capture_work_avg_us=%lu max_us=%lu blocks=%lu stack_hwm=%lu min_heap=%u\n",(unsigned long)(w.blocks?w.processingUs/w.blocks:0),(unsigned long)w.maxProcessingUs,(unsigned long)w.blocks,(unsigned long)w.stackHwm,unsigned(ESP.getMinFreeHeap()));
}
struct MicPins {
  static constexpr gpio_num_t clock=static_cast<gpio_num_t>(PIN_PDM_CLK);
  static constexpr gpio_num_t data=static_cast<gpio_num_t>(PIN_PDM_DATA);
  bool checked(const char* step,esp_err_t rc){if(rc!=ESP_OK)Serial.printf("[MIC-POWER] %s: %s\n",step,esp_err_to_name(rc));return rc==ESP_OK;}
  bool releaseClockHold(){bool ok=checked("release RTC hold",rtc_gpio_hold_dis(clock));return checked("RTC deinit",rtc_gpio_deinit(clock))&&ok;}
  bool clockDigitalLow(){bool ok=checked("clock reset",gpio_reset_pin(clock));ok=checked("clock level",gpio_set_level(clock,0))&&ok;return checked("clock output",gpio_set_direction(clock,GPIO_MODE_OUTPUT))&&ok;}
  bool dataFloatingInput(){bool ok=checked("data reset",gpio_reset_pin(data));ok=checked("data input",gpio_set_direction(data,GPIO_MODE_INPUT))&&ok;return checked("data floating",gpio_set_pull_mode(data,GPIO_FLOATING))&&ok;}
  bool clockRtcLow(){bool ok=checked("clock RTC init",rtc_gpio_init(clock));ok=checked("clock RTC level",rtc_gpio_set_level(clock,0))&&ok;ok=checked("clock RTC direction",rtc_gpio_set_direction(clock,RTC_GPIO_MODE_OUTPUT_ONLY))&&ok;ok=checked("clock pullup off",rtc_gpio_pullup_dis(clock))&&ok;return checked("clock pulldown off",rtc_gpio_pulldown_dis(clock))&&ok;}
  bool holdClock(){return checked("clock RTC hold",rtc_gpio_hold_en(clock));}
  void waitMs(unsigned n){delay(n);}
};
MicPins micPins;
bool micIdlePins(){bool ok=ssmicpower::idle(micPins);Serial.printf("[MIC-POWER] clock low/data input: %s\n",ok?"OK":"ERROR");return ok;}
void uninstallMic(){
  if(!micInstalled||micRunning)return;
  esp_err_t rc=i2s_driver_uninstall(I2S_NUM_0);
  Serial.printf("[MIC-POWER] I2S uninstall: %s\n",esp_err_to_name(rc));
  if(rc==ESP_OK){micInstalled=false;micEvents=nullptr;}
}
void syncAudio(){
  if(audioMuted.load()!=muted)flushAudio=true;
  cfgNotification=s.notification;audioMuted=muted;
  micProfile=ssmic::pack({unsigned(s.wide?20:s.low[s.mode]),unsigned(s.wide?8000:s.high[s.mode]),unsigned(s.gain[s.mode])});
}
// One capture task for every configuration; expensive bench diagnostics compile out.
void audioTask(void*){
  int16_t in[ssmic::BlockSamples],out[ssmic::BlockSamples*2];
#ifdef SUPERSCOPE_MIC_LAB
  ssmic::Pipeline pipeline;
#else
  ssmic::StandardPipeline pipeline;
#endif
  MicWindow window;uint32_t windowAt=millis();
  ssmic::BlockStats block;
  ssanalysis::Extractor analysisExtract;
  ssmicpower::Warmup warmup(SAMPLE_RATE);
  uint32_t captureVisualToken=ssvisual::Off;
  ssvisual::PeakReducer peaks;
  while(!stopMicRequested){
#ifdef SUPERSCOPE_RECORD_LAB
    const uint32_t recGen=recordGeneration.load();
#endif
    size_t n=0;const esp_err_t rc=i2s_read(I2S_NUM_0,in,sizeof(in),&n,pdMS_TO_TICKS(30));
    const uint32_t workStart=micros();
    bool captureFault=false;
    if(micEvents){
      if(uxQueueSpacesAvailable(micEvents)==0){captureFault=true;
        ++window.queueFull;
      }
      i2s_event_t e;
      for(unsigned i=0;i<16&&xQueueReceive(micEvents,&e,0)==pdTRUE;++i){
        if(e.type==I2S_EVENT_RX_Q_OVF||e.type==I2S_EVENT_DMA_ERROR){captureFault=true;
          if(e.type==I2S_EVENT_RX_Q_OVF)++window.rxOverflow;else ++window.dmaError;
        }
      }
    }
    const bool malformed=n>sizeof(in)||(n%sizeof(int16_t));
    const bool validRead=rc==ESP_OK&&n&&!malformed&&!captureFault;
    if(validRead&&warmup.discard(n/sizeof(int16_t))){
      windowAt=millis();window=MicWindow{};
      continue;
    }
    if(!validRead||!pipeline.process(in,n/sizeof(int16_t),out,ssmic::unpack(micProfile.load()),block)){
      micReady=false;flushAudio=true;inputDb=-99;++analysisFaults;
      if(rc!=ESP_OK){++window.errors;window.lastError=rc;}
      else if(!n)++window.empty;
      else if(!captureFault||malformed)++window.malformed;
      spectrumMailbox.fault();peaks.reset();
      portENTER_CRITICAL(&samplesMux);liveWave.clear(captureVisualToken);portEXIT_CRITICAL(&samplesMux);
#ifdef SUPERSCOPE_RECORD_LAB
      recordCapture(recGen,nullptr,0,true);
#endif
      vTaskDelay(1);
    }else{
      micReady=true;
      if(!analysisExtract.feed(in,block.samples,analysisToken.load(),millis(),analysisQueue))++analysisFaults;
      const uint32_t vt=visualToken.load();
      if(vt!=captureVisualToken){captureVisualToken=vt;peaks.reset();
        portENTER_CRITICAL(&samplesMux);liveWave.clear(vt);portEXIT_CRITICAL(&samplesMux);}
      if(ssvisual::isSpectrum(vt))spectrumMailbox.feed(in,block.samples,vt,millis());
      else if(ssvisual::active(vt)){
        int16_t reduced[3];unsigned count=peaks.feed(in,block.samples,reduced);
        if(count){portENTER_CRITICAL(&samplesMux);liveWave.append(reduced,count,millis());portEXIT_CRITICAL(&samplesMux);}
      }
#ifdef SUPERSCOPE_RECORD_LAB
      recordCapture(recGen,in,block.samples,false);
#endif
      window.samples+=block.samples;window.clips+=block.inputClips;window.limited+=block.limited;
      window.sumSquares+=block.rms*block.rms*block.samples;
#ifdef SUPERSCOPE_MIC_LAB
      window.zeros+=block.zeros;window.minimum=std::min(window.minimum,int(block.minimum));window.maximum=std::max(window.maximum,int(block.maximum));
#endif
      inputDb=block.dbfs;
      if(block.inputClips)clipCount+=block.inputClips;
      if(block.limited)limiterCount+=block.limited;
      if(streamActive&&!audioMuted&&!audioTestEnabled&&audioBuf){
        const size_t bytes=block.samples*4;
        if(xStreamBufferSpacesAvailable(audioBuf)<bytes||xStreamBufferSend(audioBuf,out,bytes,0)!=bytes)++overflows;
      }
    }
    if(validRead){const uint32_t elapsed=micros()-workStart;window.processingUs+=elapsed;window.maxProcessingUs=std::max(window.maxProcessingUs,elapsed);++window.blocks;}
    const uint32_t now=millis();
    if(now-windowAt>=1000){window.duration=now-windowAt;if(!window.samples)inputDb=-99;
      else window.dbfs=int(std::max(-99.f,20.f*log10f(std::max(sqrtf(window.sumSquares/window.samples)/32768.f,.000011f))));
      window.stackHwm=uxTaskGetStackHighWaterMark(nullptr);
      portENTER_CRITICAL(&micMux);micPublished=window;++micWindowSeq;portEXIT_CRITICAL(&micMux);
      window=MicWindow{};windowAt=now;}
  }
  spectrumMailbox.fault();
  portENTER_CRITICAL(&samplesMux);liveWave.clear(captureVisualToken);portEXIT_CRITICAL(&samplesMux);
  micReady=false;micRunning=false;vTaskDelete(nullptr);
}
bool startMic(){
  if(micInstalled||micRunning)return false;
  micReady=false;stopMicRequested=false;
  if(!micIdlePins()){micError=ESP_FAIL;return false;}
  i2s_config_t c={};c.mode=(i2s_mode_t)(I2S_MODE_MASTER|I2S_MODE_RX|I2S_MODE_PDM);
  c.sample_rate=SAMPLE_RATE;c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  // Soldered documents SEL=GND as right channel; verify on the physical breakout.
  c.channel_format=I2S_CHANNEL_FMT_ONLY_RIGHT;c.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;c.dma_buf_count=4;c.dma_buf_len=256;c.use_apll=false;
  Serial.printf("[MIC] I2S0 PDM RX requested fs=%d CLK=%d DATA=%d SEL=LOW/right, DMA=4x256\n",SAMPLE_RATE,PIN_PDM_CLK,PIN_PDM_DATA);
  esp_err_t rc=i2s_driver_install(I2S_NUM_0,&c,16,&micEvents);
  Serial.printf("[MIC] driver install: %s\n",esp_err_to_name(rc));
  if(rc!=ESP_OK){micError=rc;micIdlePins();return false;}
  micInstalled=true;
  i2s_pin_config_t pins={};pins.mck_io_num=I2S_PIN_NO_CHANGE;pins.bck_io_num=I2S_PIN_NO_CHANGE;
  pins.ws_io_num=PIN_PDM_CLK;pins.data_out_num=I2S_PIN_NO_CHANGE;pins.data_in_num=PIN_PDM_DATA;
  rc=i2s_set_pin(I2S_NUM_0,&pins);
  Serial.printf("[MIC] set pins: %s\n",esp_err_to_name(rc));
  if(rc==ESP_OK)rc=i2s_set_pdm_rx_down_sample(I2S_NUM_0,I2S_PDM_DSR_8S);
  Serial.printf("[MIC] pin/downsample configuration: %s; expected PDM clock=%lu Hz\n",esp_err_to_name(rc),(unsigned long)SAMPLE_RATE*64);
  if(rc!=ESP_OK){micError=rc;uninstallMic();micIdlePins();return false;}
  micRunning=true;
  if(xTaskCreatePinnedToCore(audioTask,"pdm",4096,nullptr,3,nullptr,1)!=pdPASS){micRunning=false;uninstallMic();micIdlePins();micError=-1;return false;}
  Serial.println("[MIC] capture task started; discarding first 100 ms of PCM; sample arrival does not establish mic presence");
  return true;
}
// Render the source without volume scaling; one final pass handles smooth
// listening and notification levels. A pending downward AVRCP request no
// longer discards queued PCM or resets the reference melody.
void drainAudio(){
  if(!audioBuf)return;
  uint8_t trash[256];
  size_t remaining=xStreamBufferBytesAvailable(audioBuf);
  while(remaining){const size_t got=xStreamBufferReceive(audioBuf,trash,std::min(remaining,sizeof trash),0);if(!got)break;remaining-=got;}
}
int32_t basePCM(uint8_t* data,int32_t len,int target,bool& isAlert){
  if(len==-1){flushAudio=true;return 0;}
  if(len<=0||!data)return 0;
  memset(data,0,len);
  bool flushing=flushAudio.exchange(false);
  const bool active=streamActive.load() && !audioMuted.load();
  uint32_t request=chimeRequest.load();
  if(flushing||!active||target<0){listeningLevel.reset();alertLevel.reset();}
  if(flushing){chimePlaying=false;audioTest.reset();}
  if(target<0||!active){
    if(!active){chimeSeen=request;chimePlaying=false;}
    drainAudio();
    return len;
  }
  if(audioTestEnabled.load()){
    chimeSeen=request;chimePlaying=false;
    drainAudio();
    audioTest.setGain(30);
    for(int32_t i=0;i+3<len;i+=4){int16_t v=audioTest.next(SAMPLE_RATE);memcpy(data+i,&v,2);memcpy(data+i+2,&v,2);}
    return len;
  }
  audioTest.reset();
  if(request!=chimeSeen){chimeSeen=request;if(target>0){chimeFrame=0;chimePlaying=true;}}
  if(chimePlaying){
    isAlert=true;
    drainAudio();
    const int notif=cfgNotification.load();
    for(int32_t i=0;i+3<len;i+=4){
      int16_t v=notificationPCM(connectionNote(chimeFrame++,SAMPLE_RATE),notif);
      memcpy(data+i,&v,2);memcpy(data+i+2,&v,2);
      if(chimeFrame>=SAMPLE_RATE*82/100){chimePlaying=false;break;}
    }
    return len;
  }
  if(audioBuf){
    if(flushing||!micReady){drainAudio();return len;}
    size_t got=xStreamBufferReceive(audioBuf,data,(size_t)len & ~size_t(3),0);
    if(got<(size_t)len)underflows++;
  }
  return len;
}

// The raw recording/analysis path remains independent of these playback ramps.
int32_t pcmCallback(uint8_t* data,int32_t len){
  const int target=playbackTarget.load();
  const float levelTarget=ssvolume::softwareScale(target,playbackCurve.load());
  const float alertTarget=ssvolume::softwareScale(playbackAlertTarget.load(),0);
  bool isAlert=false;
  int32_t result=basePCM(data,len,target,isAlert);
  static uint32_t seen=0;static unsigned frame=0;
  uint32_t req=warningRequest.load();if(req!=seen){seen=req;frame=0;}
  if(result<=0)return result;
  if(target<0||!streamActive.load()||audioMuted.load()){
    memset(data,0,result);listeningLevel.reset();alertLevel.reset();return result;
  }
  const bool warning=warningEnabled.load();
  const int notif=cfgNotification.load();
  uint32_t limited=0;
  for(int32_t i=0;i+3<result;i+=4){
    const float level=listeningLevel.nextScale(levelTarget);
    const float alert=alertLevel.nextScale(target==0?0:alertTarget);
    const float scale=isAlert?alert:level;
    int16_t l,r;memcpy(&l,data+i,2);memcpy(&r,data+i+2,2);
    float a=0;
    if(warning&&frame<SAMPLE_RATE*215/100)a=notificationPCM(warningNote(frame++,SAMPLE_RATE),notif)*alert;
    float left=l*scale+a,right=r*scale+a;
    if(fabsf(left)>8192||fabsf(right)>8192)++limited;
    l=limitedPCM(left);r=limitedPCM(right);memcpy(data+i,&l,2);memcpy(data+i+2,&r,2);
  }
  if(limited)limiterCount+=limited;
  return result;
}

// Native ESP-IDF 4.4 Bluetooth Classic source. Callbacks post fixed-size events
// to the Arduino loop; all UI, NVS, connection policy lives on that loop.
enum EventKind { FOUND, SCAN_STARTED, SCAN_STOPPED, PROFILE_READY, CONNECTION, AUDIO_STATE, MEDIA_ACK, AUTH_RESULT, ACL_UP, ACL_DOWN, SECURITY_REQUEST, PROFILE_DOWN, BOND_REMOVED, RC_LINK, RC_FEATURES, RC_CAPS, RC_ACK, RC_NOTIFY, LAB_COMPARE, SSP_COMPARE, SDP_UUID, SDP_DONE, KEY_NOTICE };
struct BtEvent {EventKind kind; int a=0,b=0;uint8_t addr[6]={};char name[64]={};int rssi=-127;bool audio=false;};
QueueHandle_t events=nullptr;
std::atomic<uint32_t> droppedEvents{0};
portMUX_TYPE peerMux=portMUX_INITIALIZER_UNLOCKED;
uint8_t allowed[6]={};bool allowPeer=false;
void authorize(const uint8_t* a){portENTER_CRITICAL(&peerMux);allowPeer=a!=nullptr;if(a)memcpy(allowed,a,6);portEXIT_CRITICAL(&peerMux);}
bool permitted(const uint8_t* a){portENTER_CRITICAL(&peerMux);bool ok=allowPeer&&memcmp(a,allowed,6)==0;portEXIT_CRITICAL(&peerMux);return ok;}
bool post(const BtEvent& e){if(events&&xQueueSend(events,&e,0)==pdTRUE)return true;droppedEvents++;return false;}
void gapCallback(esp_bt_gap_cb_event_t ev,esp_bt_gap_cb_param_t* p){
  BtEvent e{};
  switch(ev){
    case ESP_BT_GAP_DISC_RES_EVT:{
      e.kind=FOUND;memcpy(e.addr,p->disc_res.bda,6);uint32_t cod=0;uint8_t* eir=nullptr;
      for(int i=0;i<p->disc_res.num_prop;i++){
        auto &pr=p->disc_res.prop[i];
        if(pr.type==ESP_BT_GAP_DEV_PROP_COD && pr.len>=4)memcpy(&cod,pr.val,4);
        if(pr.type==ESP_BT_GAP_DEV_PROP_RSSI && pr.len>=1)e.rssi=*(int8_t*)pr.val;
        if(pr.type==ESP_BT_GAP_DEV_PROP_BDNAME){size_t n=min((int)sizeof(e.name)-1,(int)pr.len);memcpy(e.name,pr.val,n);e.name[n]=0;}
        if(pr.type==ESP_BT_GAP_DEV_PROP_EIR)eir=(uint8_t*)pr.val;
      }
      if(!e.name[0]&&eir){uint8_t n=0;uint8_t* name=esp_bt_gap_resolve_eir_data(eir,ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME,&n);
        if(!name)name=esp_bt_gap_resolve_eir_data(eir,ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME,&n);
        if(name&&n){n=min((int)n,(int)sizeof(e.name)-1);memcpy(e.name,name,n);e.name[n]=0;}}
      // Class of Device is a hint, not definitive A2DP service detection.
      e.a=cod;e.audio=((cod>>8)&0x1F)==4 || (cod & ((1UL<<18)|(1UL<<21)|(1UL<<22)));
      post(e);break;}
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:e.kind=p->disc_st_chg.state==ESP_BT_GAP_DISCOVERY_STARTED?SCAN_STARTED:SCAN_STOPPED;post(e);break;
    case ESP_BT_GAP_CFM_REQ_EVT:{
#ifdef SUPERSCOPE_SPP_LAB
      if(sppLab.interceptPairing()){
        if(sppLab.isCandidate(p->cfm_req.bda)){e.kind=LAB_COMPARE;e.a=p->cfm_req.num_val;memcpy(e.addr,p->cfm_req.bda,6);post(e);}
        else esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda,false);
        break;
      }
#endif
      if(compatCompare&&permitted(p->cfm_req.bda)){
        e.kind=SSP_COMPARE;e.a=p->cfm_req.num_val;memcpy(e.addr,p->cfm_req.bda,6);
        if(!post(e))esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda,false); // fail closed on queue loss
      }else{e.kind=SECURITY_REQUEST;e.a=1;memcpy(e.addr,p->cfm_req.bda,6);e.b=permitted(e.addr);post(e);esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda,e.b);}break;}
    case ESP_BT_GAP_PIN_REQ_EVT:{
#ifdef SUPERSCOPE_SPP_LAB
      if(sppLab.interceptPairing()){esp_bt_pin_code_t rejected={};esp_bt_gap_pin_reply(p->pin_req.bda,false,0,rejected);break;}
#endif
      e.kind=SECURITY_REQUEST;e.a=2;memcpy(e.addr,p->pin_req.bda,6);e.b=permitted(e.addr)&&!compatCompare;post(e);esp_bt_pin_code_t pin={};memset(pin,'0',sizeof(pin));esp_bt_gap_pin_reply(p->pin_req.bda,e.b,p->pin_req.min_16_digit?16:4,pin);break;}
    case ESP_BT_GAP_KEY_NOTIF_EVT:e.kind=KEY_NOTICE;e.a=1;memcpy(e.addr,p->key_notif.bda,6);post(e);break;
    case ESP_BT_GAP_KEY_REQ_EVT:e.kind=KEY_NOTICE;e.a=2;memcpy(e.addr,p->key_req.bda,6);post(e);esp_bt_gap_ssp_passkey_reply(p->key_req.bda,false,0);break;
    case ESP_BT_GAP_RMT_SRVCS_EVT:{
      // SDK-owned UUID list expires on callback return. Copy bounded text to queue.
      const auto& q=p->rmt_srvcs;int count=q.uuid_list?q.num_uuids:0;bool sink=false;
      for(int i=0;i<count;++i){const auto& u=q.uuid_list[i];
        if(ssbt::audioSinkUuid(u.len,u.len==ESP_UUID_LEN_16?u.uuid.uuid16:u.len==ESP_UUID_LEN_32?u.uuid.uuid32:0,u.len==ESP_UUID_LEN_128?u.uuid.uuid128:nullptr))sink=true;
        if(i>=12)continue;
        BtEvent item{};item.kind=SDP_UUID;memcpy(item.addr,q.bda,6);item.a=i;
        if(u.len==ESP_UUID_LEN_16)snprintf(item.name,sizeof(item.name),"%04X",unsigned(u.uuid.uuid16));
        else if(u.len==ESP_UUID_LEN_32)snprintf(item.name,sizeof(item.name),"%08lX",(unsigned long)u.uuid.uuid32);
        else if(u.len==ESP_UUID_LEN_128){for(int j=0;j<16;++j)snprintf(item.name+2*j,3,"%02X",unsigned(u.uuid.uuid128[j]));}
        else snprintf(item.name,sizeof(item.name),"unknown length %u",unsigned(u.len));
        post(item);
      }
      e.kind=SDP_DONE;e.a=q.stat;e.b=count;e.audio=sink;memcpy(e.addr,q.bda,6);post(e);break;}
    case ESP_BT_GAP_REMOVE_BOND_DEV_COMPLETE_EVT:e.kind=BOND_REMOVED;e.a=p->remove_bond_dev_cmpl.status;memcpy(e.addr,p->remove_bond_dev_cmpl.bda,6);post(e);break;
    case ESP_BT_GAP_AUTH_CMPL_EVT:e.kind=AUTH_RESULT;e.a=p->auth_cmpl.stat;memcpy(e.addr,p->auth_cmpl.bda,6);post(e);break;
    case ESP_BT_GAP_ACL_CONN_CMPL_STAT_EVT:e.kind=ACL_UP;e.a=p->acl_conn_cmpl_stat.stat;e.b=p->acl_conn_cmpl_stat.handle;memcpy(e.addr,p->acl_conn_cmpl_stat.bda,6);post(e);break;
    case ESP_BT_GAP_ACL_DISCONN_CMPL_STAT_EVT:e.kind=ACL_DOWN;e.a=p->acl_disconn_cmpl_stat.reason;e.b=p->acl_disconn_cmpl_stat.handle;memcpy(e.addr,p->acl_disconn_cmpl_stat.bda,6);post(e);break;
    default:break;
  }
}
void a2dpCallback(esp_a2d_cb_event_t ev,esp_a2d_cb_param_t* p){
  BtEvent e{};
  switch(ev){
    case ESP_A2D_PROF_STATE_EVT:e.kind=p->a2d_prof_stat.init_state==ESP_A2D_INIT_SUCCESS?PROFILE_READY:PROFILE_DOWN;break;
    case ESP_A2D_CONNECTION_STATE_EVT:e.kind=CONNECTION;e.a=p->conn_stat.state;e.b=p->conn_stat.disc_rsn;memcpy(e.addr,p->conn_stat.remote_bda,6);break;
    case ESP_A2D_AUDIO_STATE_EVT:e.kind=AUDIO_STATE;e.a=p->audio_stat.state;memcpy(e.addr,p->audio_stat.remote_bda,6);break;
    case ESP_A2D_MEDIA_CTRL_ACK_EVT:e.kind=MEDIA_ACK;e.a=p->media_ctrl_stat.cmd;e.b=p->media_ctrl_stat.status;break;
    default:return;
  }post(e);
}
void avrcCallback(esp_avrc_ct_cb_event_t ev,esp_avrc_ct_cb_param_t* p){
  BtEvent e{};
  switch(ev){
    case ESP_AVRC_CT_CONNECTION_STATE_EVT:e.kind=RC_LINK;e.a=p->conn_stat.connected;memcpy(e.addr,p->conn_stat.remote_bda,6);break;
    case ESP_AVRC_CT_REMOTE_FEATURES_EVT:e.kind=RC_FEATURES;e.a=p->rmt_feats.feat_mask;e.b=p->rmt_feats.tg_feat_flag;memcpy(e.addr,p->rmt_feats.remote_bda,6);break;
    case ESP_AVRC_CT_GET_RN_CAPABILITIES_RSP_EVT:e.kind=RC_CAPS;e.a=p->get_rn_caps_rsp.evt_set.bits;e.b=esp_avrc_rn_evt_bit_mask_operation(ESP_AVRC_BIT_MASK_OP_TEST,&p->get_rn_caps_rsp.evt_set,ESP_AVRC_RN_VOLUME_CHANGE);break;
    case ESP_AVRC_CT_SET_ABSOLUTE_VOLUME_RSP_EVT:e.kind=RC_ACK;e.a=p->set_volume_rsp.volume;break;
    case ESP_AVRC_CT_CHANGE_NOTIFY_EVT:if(p->change_ntf.event_id!=ESP_AVRC_RN_VOLUME_CHANGE)return;e.kind=RC_NOTIFY;e.a=p->change_ntf.event_parameter.volume;break;
    default:return;
  }post(e);
}
struct Device{uint8_t addr[6];String name;int rssi;};
std::vector<Device> devices;
enum class Page { Home, Settings, Bluetooth, PairPrep, Discover, SavedPeers, ForgetPeers, BtSettings, BtCompat, SspConfirm, ConnectProgress, Audio, Display, Modes, Power, Diagnostics, System, ConfirmReset, ConfirmForget, ConfirmMic, ConfirmBT, ConfirmPair };
uint8_t selectedPeer[6]={};
Page forgetBack=Page::ForgetPeers;
Page wizardOrigin=Page::SavedPeers;Device wizardDevice{};
Page page=Page::Home;Page compareOrigin=Page::ConnectProgress;
bool comparePending=false;uint8_t comparePeer[6]={};uint32_t compareCode=0,compareAt=0;
int cursor=0;int selectedDevice=-1;int gainProfile=0;
void go(Page p){page=p;cursor=0;if(p==Page::Audio)gainProfile=s.mode;dirty=true;}
String message;uint32_t messageUntil=0;
void toast(const String& msg){message=msg;messageUntil=millis()+2600;dirty=true;Serial.println(msg);}
String mac(const uint8_t* a){char b[18];snprintf(b,sizeof(b),"%02X:%02X:%02X:%02X:%02X:%02X",a[0],a[1],a[2],a[3],a[4],a[5]);return String(b);}
bool btReady=false,scanning=false,connecting=false,connected=false,pendingConnect=false,manualStop=false;
uint8_t target[6]={};String targetName;String btStatus="Starting";
uint32_t nextRetry=0,nextMedia=0,connectAt=0,connectDeadline=0,scanAt=0,profileAt=0,chimeAt=0;int attempts=0;
bool wifiInitialized=false,wifiOff=false,chimeOnConnect=false;
String btError="None",wifiError="None",bondStatus="Unknown",lastLink="None";
uint32_t lastLinkMs=0,disconnectAt=0,lastAuthAt=0;unsigned authSuccesses=0;bool a2dpEstablished=false;bool disconnectPending=false;
bool forgetPending=false,forgetIssued=false,scanAfterDisconnect=false,switchAfterDisconnect=false;
uint8_t forgetPeer[6]={};Device switchDevice{};
uint32_t forgetAt=0,settleUntil=0;
bool teardownTimedOut=false;
ssvolume::Session volSession;
bool rcInitialized=false,rcLinked=false,rcCapsKnown=false,rcVolumeCap=false,rcSubscribed=false;
uint8_t rcPeer[6]={};int lastMethod=-1;uint8_t rcLabel=0,rcNotifyLabel=14;
String rcReason="Not connected";
const char* methodName(){return s.volumeMethod==ssvolume::Auto?"Auto":s.volumeMethod==ssvolume::Native?"Native":"Software";}
const char* activeVolumeName(){return !connected?"Offline":volSession.active==ssvolume::Waiting?"Checking":volSession.active==ssvolume::Remote?"AVRCP":"Software";}
uint8_t nextRcLabel(){rcLabel=(rcLabel+1)%14;return rcLabel;}
void publishVolume(){
  int next=connected&&!sleeping&&!manualStop?volSession.target(s.volume):-1;
  playbackCurve=volSession.active==ssvolume::Remote?0:s.volumeCurve;
  playbackAlertTarget=next<0?0:volSession.alertTarget(s.volume);
  if(playbackTarget.exchange(next)!=next)dirty=true;
}
void volumeFallback(const char* why){
  volSession.fallback();rcReason=why;rcSubscribed=false;publishVolume();dirty=true;
  Serial.printf("[AVRCP] software fallback: %s; remote volume may remain at last setting\n",why);
}
void volumeFromPeer(int value){
  int p=ssvolume::fromWire(value);if(s.volume==p)return;
  // Observed peer state, not a user button action; no inactivity reset or command echo.
  s.volume=p;syncAudio();changed();companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));
}
void subscribeVolume(){
  if(!rcVolumeCap||!rcLinked||volSession.active!=ssvolume::Remote)return;
  esp_err_t rc=esp_avrc_ct_send_register_notification_cmd((rcNotifyLabel=rcNotifyLabel==14?15:14),ESP_AVRC_RN_VOLUME_CHANGE,0);
  rcSubscribed=rc==ESP_OK;Serial.printf("[AVRCP] register volume notification: %s\n",esp_err_to_name(rc));
}
void startVolumeSession(){
  volSession.begin(millis(),s.volumeMethod,rcInitialized);lastMethod=s.volumeMethod;rcSubscribed=false;
  rcReason=volSession.active==ssvolume::Waiting?"Detecting":"Software selected/unavailable";publishVolume();
}
void endVolumeSession(){volSession=ssvolume::Session();rcLinked=false;rcCapsKnown=false;rcVolumeCap=false;rcSubscribed=false;rcReason="Disconnected";publishVolume();}
void serviceVolume(uint32_t now){
  if(!connected||sleeping||manualStop){playbackAlertTarget=0;playbackTarget=-1;return;}
  if(lastMethod!=s.volumeMethod){
    lastMethod=s.volumeMethod;
    if(s.volumeMethod==ssvolume::Software){volumeFallback("Software selected");}
    else if(volSession.active==ssvolume::Local){rcReason="Reconnect to try native";Serial.println("[AVRCP] reconnect earbuds to try native mode");}
  }
  if(volSession.expired(now)){volumeFallback("Capability/command timeout");return;}
  if(volSession.active==ssvolume::Waiting&&rcLinked&&rcCapsKnown&&!rcVolumeCap){volumeFallback("No volume notification capability");return;}
  if(rcLinked&&permitted(rcPeer)&&rcCapsKnown&&rcVolumeCap&&volSession.ready(s.volume,now)){
    volSession.request(s.volume,now);
    esp_err_t rc=esp_avrc_ct_send_set_absolute_volume_cmd(nextRcLabel(),volSession.sent);
    Serial.printf("[AVRCP] set volume %d%% wire=%d: %s\n",s.volume,volSession.sent,esp_err_to_name(rc));
    if(rc!=ESP_OK){volumeFallback("Set volume request rejected");return;}
  }
  publishVolume();
}
const char* connName(int n){switch(n){case 0:return "DISCONNECTED";case 1:return "CONNECTING";case 2:return "CONNECTED";case 3:return "DISCONNECTING";default:return "UNKNOWN";}}
void logBonds(){
  int n=esp_bt_gap_get_bond_device_num();bool found=false;
  Serial.printf("[BT %lu] bond count=%d saved=%s\n",(unsigned long)millis(),n,hasSaved?mac(saved).c_str():"none");
  if(n<0||n>64){bondStatus="Unavailable";return;}
  if(n){esp_bd_addr_t* list=(esp_bd_addr_t*)malloc(n*sizeof(esp_bd_addr_t));if(!list){bondStatus="No memory";return;}
    esp_err_t rc=esp_bt_gap_get_bond_device_list(&n,list);
    if(rc!=ESP_OK){Serial.printf("[BT] bond list error %s\n",esp_err_to_name(rc));free(list);bondStatus="Read error";return;}
    for(int i=0;i<n;i++){Serial.printf("[BT] bond[%d]=%s\n",i,mac(list[i]).c_str());if(hasSaved&&!memcmp(list[i],saved,6))found=true;}free(list);}
  bondStatus=!hasSaved?"No saved peer":found?"Present":"Missing";
  Serial.printf("[BT] saved bond: %s\n",bondStatus.c_str());
}
void importBonds(){
#ifndef SUPERSCOPE_SPP_LAB
  int n=esp_bt_gap_get_bond_device_num();if(n<=0||n>64)return;
  esp_bd_addr_t list[64];if(esp_bt_gap_get_bond_device_list(&n,list)!=ESP_OK)return;
  for(int i=0;i<n;++i)if(savedPeers.find(list[i])<0)rememberPeer(list[i],mac(list[i]));
#endif
}
void scheduleRetry(){
  if(!ssbt::retryAllowed(manualStop,reconnectPaused,sleeping,s.reconnect,hasSaved,ssbt::same(target,saved),attempts,s.retries)){nextRetry=0;Serial.println("[BT] retry not scheduled (policy/limit/no saved peer)");return;}
  unsigned wait=retryDelayMs(attempts);nextRetry=millis()+wait;
  Serial.printf("[BT %lu] retry in %u ms (attempt %d failed)\n",(unsigned long)millis(),wait,attempts);
}
bool btStep(const char* stage,esp_err_t rc){
  Serial.printf("[BT %lu] %s: %s (0x%x), heap=%u, largest=%u\n",(unsigned long)millis(),stage,esp_err_to_name(rc),(unsigned)rc,(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  if(rc!=ESP_OK){btError=String(stage)+": "+esp_err_to_name(rc);btStatus=String(stage)+" failed";return false;}return true;
}
bool wifiStep(const char* stage,esp_err_t rc){
  Serial.printf("[WIFI] %s: %s (0x%x), heap=%u\n",stage,esp_err_to_name(rc),(unsigned)rc,(unsigned)ESP.getFreeHeap());
  if(rc!=ESP_OK){wifiError=String(stage)+": "+esp_err_to_name(rc);return false;}return true;
}
void initWifiOff(){
  esp_err_t rc=esp_netif_init();if(rc!=ESP_OK&&rc!=ESP_ERR_INVALID_STATE){wifiStep("netif",rc);return;}
  rc=esp_event_loop_create_default();if(rc!=ESP_OK&&rc!=ESP_ERR_INVALID_STATE){wifiStep("event loop",rc);return;}
  wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();cfg.nvs_enable=0;
  // Reserve fewer buffers for an intentionally inactive driver.
  cfg.static_rx_buf_num=4;cfg.dynamic_rx_buf_num=8;cfg.dynamic_tx_buf_num=8;
  if(!wifiStep("driver init",esp_wifi_init(&cfg)))return;
  wifiInitialized=true;
  if(!wifiStep("mode NULL",esp_wifi_set_mode(WIFI_MODE_NULL)))return;
  rc=esp_wifi_stop();if(rc!=ESP_OK&&rc!=ESP_ERR_WIFI_NOT_STARTED){wifiStep("stop",rc);return;}
  wifi_mode_t mode;wifiOff=wifiStep("read mode",esp_wifi_get_mode(&mode))&&mode==WIFI_MODE_NULL;
  Serial.printf("[WIFI] initialized=%d; radio %s; never started\n",wifiInitialized,wifiOff?"OFF":"unconfirmed");
}

void clearBonds(){
  int n=esp_bt_gap_get_bond_device_num();if(n<=0)return;
  esp_bd_addr_t* list=(esp_bd_addr_t*)malloc(n*sizeof(esp_bd_addr_t));if(!list)return;
  if(esp_bt_gap_get_bond_device_list(&n,list)==ESP_OK)for(int i=0;i<n;i++)esp_bt_gap_remove_bond_device(list[i]);
  free(list);
}
bool initBT(){
  // Arduino ESP32 2.0.17 initArduino() can release all BT controller RAM
  // if the BT HAL is not linked (weak btInUse() returns false).
  // Referencing btStarted() links that HAL and its strong btInUse() hook.
  const bool halStarted=btStarted();
  const auto controllerState=esp_bt_controller_get_status();
  Serial.printf("[BT] HAL started=%d; controller state=%d; heap=%u\n",
                halStarted,(int)controllerState,(unsigned)ESP.getFreeHeap());
  if(halStarted||controllerState!=ESP_BT_CONTROLLER_STATUS_IDLE)
    return btStep("Controller must be idle",ESP_ERR_INVALID_STATE);
  events=xQueueCreate(32,sizeof(BtEvent));if(!events){btError="Event queue allocation";return false;}
  esp_err_t release=esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
  if(release==ESP_ERR_INVALID_STATE){
    // IDF also returns INVALID_STATE when this memory was already released.
    // If all BT RAM is gone, the following controller init will fail explicitly.
    Serial.println("[BT] BLE release returned INVALID_STATE while idle; checking Classic controller init");
  }else if(!btStep("BLE memory release",release))return false;
  esp_bt_controller_config_t cfg=BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  cfg.mode=ESP_BT_MODE_CLASSIC_BT;
  // IDF 4.4 requires cfg.mode to match controller_enable. Preserve other SDK defaults.
  if(!btStep("Controller init",esp_bt_controller_init(&cfg)))return false;
  if(!btStep("Controller enable",esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT)))return false;
  if(!btStep("Bluedroid init",esp_bluedroid_init()))return false;
  if(!btStep("Bluedroid enable",esp_bluedroid_enable()))return false;
  if(!btStep("GAP callback",esp_bt_gap_register_callback(gapCallback)))return false;
  const uint8_t* local=esp_bt_dev_get_address();if(local)Serial.printf("[BT] local address=%s\n",mac(local).c_str());
  if(!btStep("Device name",esp_bt_dev_set_device_name("Superscope")))return false;
  if(!btStep("Scan mode",esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE)))return false;
  esp_bt_io_cap_t capability=compatCompare?ESP_BT_IO_CAP_IO:ESP_BT_IO_CAP_NONE;
  Serial.printf("[BT-DIAG] SSP=%s AVRCP-controller=%s\n",compatCompare?"DisplayYesNo":"Just Works",compatNoAvrc?"disabled":"enabled");
  if(!btStep("SSP config",esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&capability,sizeof(capability))))return false;
  esp_bt_pin_code_t pin={};if(!btStep("PIN config",esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE,0,pin)))return false;
  if(prefs.getBool("clearbonds",false)){clearBonds();prefs.remove("clearbonds");}
  // Native controller is optional; failure must not prevent A2DP playback.
  if(!compatNoAvrc){esp_err_t avrc=esp_avrc_ct_register_callback(avrcCallback);
    if(avrc==ESP_OK)avrc=esp_avrc_ct_init();
    rcInitialized=avrc==ESP_OK;Serial.printf("[AVRCP] controller init: %s\n",esp_err_to_name(avrc));
  }else Serial.println("[AVRCP] controller skipped; software volume fallback");
  if(!btStep("A2DP callback",esp_a2d_register_callback(a2dpCallback)))return false;
  if(!btStep("PCM callback",esp_a2d_source_register_data_callback(pcmCallback)))return false;
  if(!btStep("A2DP init",esp_a2d_source_init()))return false;
  btStatus="Starting A2DP";profileAt=millis()+8000;return true;
}
void logLocalCod(){esp_bt_cod_t cod{};esp_err_t rc=esp_bt_gap_get_cod(&cod);
  if(rc==ESP_OK)Serial.printf("[BT-DIAG] local CoD major=0x%02X minor=0x%02X service=0x%03X raw=0x%06X\n",unsigned(cod.major),unsigned(cod.minor),unsigned(cod.service),unsigned((cod.service<<13)|(cod.major<<8)|(cod.minor<<2)));
  else Serial.printf("[BT-DIAG] local CoD read: %s\n",esp_err_to_name(rc));}
// Set only major/minor; do not claim additional Bluetooth profiles or services.
// IDF 4.4.7 requires CoD changes after profile initialization. The request is
// asynchronous: verify the readback before authorizing a connection in this mode.
void requestPortableCod(){
  if(!compatPortableCod||sleeping)return;
  esp_bt_cod_t cod{};cod.major=ssbt::PortableAudioMajor;cod.minor=ssbt::PortableAudioMinor;
  esp_err_t rc=esp_bt_gap_set_cod(cod,ESP_BT_SET_COD_MAJOR_MINOR);
  portableCodRequested=rc==ESP_OK;
  Serial.printf("[BT-DIAG] Portable Audio CoD request: %s (readback required before A2DP)\n",esp_err_to_name(rc));
}
bool verifyPortableCod(){
  if(!compatPortableCod)return true;
  esp_bt_cod_t cod{};const esp_err_t rc=esp_bt_gap_get_cod(&cod);
  const bool ok=portableCodRequested&&rc==ESP_OK&&ssbt::portableAudioClass(cod.major,cod.minor);
  Serial.printf("[BT-DIAG] Portable Audio CoD verified=%d read=%s major=0x%02X minor=0x%02X\n",ok,esp_err_to_name(rc),unsigned(cod.major),unsigned(cod.minor));
  if(!ok){btError="CoD not verified";btStatus="CoD check failed";toast(btError);}
  return ok;
}
void logSdkTraceConfig(){
  // Report SDK build-time thresholds; do not enable raw HCI/key logging.
#ifdef CONFIG_BT_LOG_AVDT_TRACE_LEVEL
  Serial.printf("[BT-DIAG] SDK AVDT trace level=%d\n",CONFIG_BT_LOG_AVDT_TRACE_LEVEL);
#else
  Serial.println("[BT-DIAG] SDK AVDT trace level unavailable");
#endif
#ifdef CONFIG_BT_LOG_L2CAP_TRACE_LEVEL
  Serial.printf("[BT-DIAG] SDK L2CAP trace level=%d\n",CONFIG_BT_LOG_L2CAP_TRACE_LEVEL);
#else
  Serial.println("[BT-DIAG] SDK L2CAP trace level unavailable");
#endif
#ifdef CONFIG_BT_LOG_BTM_TRACE_LEVEL
  Serial.printf("[BT-DIAG] SDK BTM trace level=%d\n",CONFIG_BT_LOG_BTM_TRACE_LEVEL);
#else
  Serial.println("[BT-DIAG] SDK BTM trace level unavailable");
#endif
}
void setConnectable(bool enabled){btStep("Connectable policy",esp_bt_gap_set_scan_mode(enabled?ESP_BT_CONNECTABLE:ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE));}
void disconnectBT();
void clearCompare(){comparePending=false;compareCode=0;if(page==Page::SspConfirm)go(compareOrigin);}
void rejectCompare(){if(!comparePending)return;esp_err_t rc=esp_bt_gap_ssp_confirm_reply(comparePeer,false);Serial.printf("[BT-DIAG] SSP comparison rejected/cancelled: %s\n",esp_err_to_name(rc));clearCompare();}
void beginScan(){
  if(sdpPending){toast("SDP busy; wait or restart");return;}
  if(!btReady){toast(!s.bt?String("Bluetooth is off"):btError=="None"?String("Bluetooth initializing"):btError);return;}
  if(forgetPending){toast("Wait for forget");return;}
  if(connected||connecting||disconnectPending||(settleUntil&&int32_t(millis()-settleUntil)<0)){const bool probe=sdpArmed;disconnectBT();sdpArmed=probe;devices.clear();scanAfterDisconnect=true;go(Page::Discover);toast("Disconnecting, then scan");return;}
  if(scanning){pendingConnect=false;manualStop=true;nextRetry=0;authorize(nullptr);if(hasSaved)pauseReconnect(true);go(Page::Discover);return;}
  scanAfterDisconnect=false;switchAfterDisconnect=false;devices.clear();manualStop=true;if(hasSaved)pauseReconnect(true);nextRetry=0;authorize(nullptr);setConnectable(false);pendingConnect=false;
  // Inquiry length is in 1.28-second units. Rounded to closest supported value.
  uint8_t units=constrain((int)lroundf(s.scanSec/1.28f),1,48);
  esp_err_t rc=esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,units,0);
  if(!btStep("Start discovery",rc)){toast(btError);return;}
  btError="None";
  scanning=true;scanAt=millis();btStatus="Discovering";go(Page::Discover);
}
const char* peerBond(const uint8_t* addr){
  int n=esp_bt_gap_get_bond_device_num();if(n<0||n>64)return "Unknown";
  esp_bd_addr_t list[64];if(n&&esp_bt_gap_get_bond_device_list(&n,list)!=ESP_OK)return "Unknown";
  for(int i=0;i<n;++i)if(ssbt::same(list[i],addr))return "Present";
  return "Missing";
}
void connectTarget(){
  pendingConnect=false;if(!btReady||connected||connecting||sleeping||disconnectPending||scanning||forgetPending||manualStop||sdpPending)return;
  if(sdpArmed){ // Explicit, one-shot probe; no A2DP or automatic retry after it.
    sdpArmed=false;sdpResult=true;sdpPending=true;sdpTimedOut=false;sdpAt=millis();memcpy(sdpPeer,target,6);
    manualStop=true;pauseReconnect(true);nextRetry=0;authorize(nullptr);setConnectable(false);
    Serial.printf("[BT-DIAG] SDP probe peer=%s (no pairing authorization)\n",mac(target).c_str());
    btStatus="SDP probing";btError="None";
    if(!btStep("SDP query",esp_bt_gap_get_remote_services(sdpPeer))){sdpPending=false;btStatus="SDP request failed";}
    dirty=true;return;
  }
  if(!verifyPortableCod()){authorize(nullptr);setConnectable(false);nextRetry=0;manualStop=true;pauseReconnect(true);dirty=true;return;}
  authorize(target);setConnectable(true);connecting=true;connectAt=millis();connectDeadline=connectAt+22000;lastAuthAt=0;authSuccesses=0;a2dpEstablished=false;btStatus="Connecting";dirty=true;
  if(attempts<1000000)attempts++;Serial.printf("[BT %lu] attempt=%d peer=%s name=%s bond=%s\n",(unsigned long)connectAt,attempts,mac(target).c_str(),targetName.c_str(),peerBond(target));
  Serial.printf("[BT-DIAG] selected peer=%s catalog=%d preferred=%d SSP=%s AVRCP-init=%d\n",mac(target).c_str(),savedPeers.find(target)>=0,hasSaved&&ssbt::same(saved,target),compatCompare?"DisplayYesNo":"Just Works",rcInitialized);
  esp_err_t rc=esp_a2d_source_connect(target);
  if(!btStep("Connect",rc)){connecting=false;btStatus="Connect failed";dirty=true;scheduleRetry();if(!nextRetry){authorize(nullptr);setConnectable(false);}}
}
bool chooseDevice(const Device& d){
  if(sdpPending){toast("SDP busy; wait or restart");return false;}
  if(!btReady||sleeping||forgetPending){toast(!s.bt?"Bluetooth is off":"Bluetooth busy");return false;}
  if(!sdpArmed&&!savedPeers.canAdd(d.addr)){toast("Saved list full; forget one");return false;}
  if(connected&&!disconnectPending&&!manualStop&&ssbt::same(target,d.addr)){toast("Already connected");return true;}
  if(connected||connecting||disconnectPending||(settleUntil&&int32_t(millis()-settleUntil)<0)){const bool probe=sdpArmed;disconnectBT();sdpArmed=probe;switchDevice=d;switchAfterDisconnect=true;toast("Switching device");return true;}
  scanAfterDisconnect=false;switchAfterDisconnect=false;pauseReconnect(true); // old preferred device must not resume before new success
  memcpy(target,d.addr,6);targetName=d.name;manualStop=false;attempts=0;nextRetry=0;
  if(scanning){pendingConnect=true;esp_bt_gap_cancel_discovery();btStatus="Stopping scan";}
  else connectTarget();return true;
}
ssbt::WizardStage connectionStage(){
  return ssbt::wizardStage(teardownTimedOut,switchAfterDisconnect,pendingConnect,ssbt::same(target,wizardDevice.addr),
    disconnectPending,connecting,connected,streamActive.load(),manualStop,nextRetry!=0);
}
void startWizardConnect(const Device& d,Page origin){
  if(sdpPending){toast("SDP busy; wait or restart");return;}
  sdpResult=false;btError="None";
  if(!chooseDevice(d))return;
  wizardDevice=d;wizardOrigin=origin;go(Page::ConnectProgress);
}
void chooseSaved(const uint8_t* addr){
  int i=savedPeers.find(addr);if(i<0){toast("No saved device");return;}
  Device d{};memcpy(d.addr,addr,6);d.name=savedPeers.peers[i].name[0]?String(savedPeers.peers[i].name):mac(addr);startWizardConnect(d,Page::SavedPeers);
}
void stopAudioTest(){
  if(audioTestEnabled.exchange(false)){companionSettings.observe(sscontrol::capture(s,muted,false));flushAudio=true;dirty=true;Serial.println("[AUDIO] Loop test stopped");}
}
void toggleAudioTest(){
  if(audioTestEnabled.load()){stopAudioTest();toast("Audio test stopped");return;}
  if(!streamActive){toast("Connect earbuds first");return;}
  if(muted){toast("Unmute first");return;}
  flushAudio=true;audioTestEnabled=true;companionSettings.observe(sscontrol::capture(s,muted,true));toast("Audio test looping");
}
void disconnectBT(){
  rejectCompare();sdpArmed=false;
  stopAudioTest();
  manualStop=true;pauseReconnect(true);nextRetry=0;pendingConnect=false;streamActive=false;chimeAt=0;
  scanAfterDisconnect=false;switchAfterDisconnect=false;
  authorize(nullptr);flushAudio=true;endVolumeSession();
  if(btReady)setConnectable(false);
  if(scanning)esp_bt_gap_cancel_discovery();
  if(btReady&&(connected||connecting||disconnectPending)){
    if(!disconnectPending||teardownTimedOut){disconnectPending=true;disconnectAt=millis();teardownTimedOut=false;btStep("Manual disconnect",esp_a2d_source_disconnect(target));}
    btStatus="Disconnecting";
  }else btStatus="Disconnected";
  dirty=true;
}
void cancelDiscoveryWizard(){
  scanAfterDisconnect=false;pendingConnect=false;
  if(scanning)esp_bt_gap_cancel_discovery();
}
void cancelConnectionWizard(){
  if(sdpPending){toast("SDP still running; wait or restart");return;}
  if(ssbt::wizardBusy(connectionStage()))disconnectBT();
}
void requestForget(const uint8_t* addr){
  if(!btReady||forgetPending||sdpPending){toast("Bluetooth must be ready");return;}
  if(!ssbt::validAddress(addr)){toast("No selected device");return;}
  memcpy(forgetPeer,addr,6);forgetPending=true;forgetIssued=false;
  if(switchAfterDisconnect&&ssbt::same(switchDevice.addr,addr))switchAfterDisconnect=false;
  // Only stop the selected peer; forgetting another saved device keeps playback.
  if((hasSaved&&ssbt::same(saved,addr))||ssbt::same(target,addr)){
    if(ssbt::same(target,addr)||(!connected&&!connecting&&!disconnectPending))disconnectBT();
  }
  toast("Removing selected device");
}
void finishForget(bool ok){
  if(ok){eraseRemembered(forgetPeer);logBonds();toast("Device forgotten");}
  else toast("Forget failed; try again");
  forgetPending=false;forgetIssued=false;
}
void serviceForget(uint32_t now){
  if(!forgetPending||sleeping)return;
  if(forgetIssued){if(now-forgetAt>5000)finishForget(false);return;}
  if(scanning||connecting||disconnectPending||(settleUntil&&int32_t(now-settleUntil)<0))return;
  // A missing bond is already removed; never erase other peers.
  int n=esp_bt_gap_get_bond_device_num();if(n<0||n>64){finishForget(false);return;}
  esp_bd_addr_t list[64];if(n&&esp_bt_gap_get_bond_device_list(&n,list)!=ESP_OK){finishForget(false);return;}
  bool found=false;for(int i=0;i<n;++i)if(ssbt::same(list[i],forgetPeer))found=true;
  if(!found){finishForget(true);return;}
  forgetIssued=true;forgetAt=now;
  if(!btStep("Remove selected bond",esp_bt_gap_remove_bond_device(forgetPeer)))finishForget(false);
}
void handleBt(const BtEvent& e){
#ifdef SUPERSCOPE_SPP_LAB
  if(e.kind==LAB_COMPARE){sppLab.numeric(e.addr,e.a,millis());return;}
  if(e.kind==AUTH_RESULT)sppLab.auth(e.addr,e.a==ESP_BT_STATUS_SUCCESS,millis());
  if(e.kind==ACL_DOWN)sppLab.aclDown(e.addr,millis());
#endif
  switch(e.kind){
    case LAB_COMPARE:break;
    case SDP_UUID:Serial.printf("[BT-DIAG] SDP peer=%s uuid[%d]=%s\n",mac(e.addr).c_str(),e.a,e.name);break;
    case SDP_DONE:
      Serial.printf("[BT-DIAG] SDP result peer=%s status=0x%02X count=%d audioSink=%d (max 12 UUIDs logged; 128-bit raw order)\n",mac(e.addr).c_str(),e.a,e.b,e.audio);
      if(sdpPending&&ssbt::same(e.addr,sdpPeer)){sdpPending=false;sdpTimedOut=false;settleUntil=millis()+1000;
        btStatus=e.a==ESP_BT_STATUS_SUCCESS?"SDP complete":"SDP failed";btError=e.a==ESP_BT_STATUS_SUCCESS?(e.audio?"Audio Sink UUID found":"No Audio Sink UUID listed"):String("SDP status ")+e.a;toast(btError);}
      break;
    case SSP_COMPARE:
      if(sleeping||manualStop||!connecting||disconnectPending||!permitted(e.addr)||!ssbt::same(e.addr,target)||comparePending){uint8_t a[6];memcpy(a,e.addr,6);esp_bt_gap_ssp_confirm_reply(a,false);break;}
      comparePending=true;memcpy(comparePeer,e.addr,6);compareCode=e.a;compareAt=millis();compareOrigin=page;go(Page::SspConfirm);
      Serial.printf("[BT-DIAG] SSP comparison requested peer=%s; waiting for local confirmation\n",mac(e.addr).c_str());break;
    case KEY_NOTICE:Serial.printf("[BT-DIAG] SSP %s peer=%s (passkey not logged; entry unsupported)\n",e.a==1?"passkey notification":"passkey entry rejected",mac(e.addr).c_str());break;
    case PROFILE_READY:btReady=true;profileAt=0;btError="None";btStatus="Ready";Serial.println("[BT] A2DP profile ready");
      logLocalCod();logSdkTraceConfig();requestPortableCod();importBonds();logBonds();manualStop=reconnectPaused;if(hasSaved&&!manualStop&&s.reconnect&&(!wokeFromSleep||s.wakeReconnect)&&!sleeping){memcpy(target,saved,6);targetName=savedName;nextRetry=millis()+500;btStatus="Reconnecting";}else if(!hasSaved&&s.scanBoot&&!sleeping&&!manualStop)beginScan();break;
    case PROFILE_DOWN:btReady=false;Serial.println("[BT] A2DP profile stopped");break;
    case SCAN_STARTED:Serial.printf("[BT %lu] inquiry started\n",(unsigned long)millis());scanning=true;btStatus="Discovering";break;
    case SCAN_STOPPED:Serial.printf("[BT %lu] inquiry ended; %u devices\n",(unsigned long)millis(),(unsigned)devices.size());scanning=false;if(pendingConnect)connectTarget();else btStatus="Scan complete";break;
    case FOUND:{
      if(!scanning||(!s.allDevices&&!e.audio))break;
      bool exists=false;for(auto &d:devices)if(!memcmp(d.addr,e.addr,6)){if(e.name[0])d.name=e.name;d.rssi=e.rssi;exists=true;break;}
      if(!exists&&devices.size()<24){Serial.printf("[BT] discovered peer=%s name=%s RSSI=%d audioHint=%d CoD=0x%06X\n",mac(e.addr).c_str(),e.name,e.rssi,e.audio,unsigned(e.a));Device d{};memcpy(d.addr,e.addr,6);d.name=e.name[0]?String(e.name):mac(e.addr);d.rssi=e.rssi;devices.push_back(std::move(d));}break;}
    case CONNECTION:
      Serial.printf("[BT %lu] A2DP %s peer=%s reason=%d (%s) permitted=%d elapsed=%lu ms\n",(unsigned long)millis(),connName(e.a),mac(e.addr).c_str(),e.b,e.a==0?(e.b==0?"normal/local-or-remote":"abnormal"):"n/a",permitted(e.addr),(unsigned long)(millis()-connectAt));
      if(e.a==ESP_A2D_CONNECTION_STATE_CONNECTING&&permitted(e.addr)&&!manualStop&&!sleeping&&!disconnectPending){if(!connecting){connectAt=millis();connectDeadline=connectAt+22000;}connecting=true;nextRetry=0;btStatus="Connecting";}
      if(e.a==ESP_A2D_CONNECTION_STATE_DISCONNECTING&&ssbt::terminalForTarget(e.addr,target,connected||connecting||disconnectPending)){if(!disconnectPending)disconnectAt=millis();disconnectPending=true;}
      if(e.a==ESP_A2D_CONNECTION_STATE_CONNECTED){
        if(sleeping||manualStop||disconnectPending||!permitted(e.addr)){Serial.printf("[BT] rejecting unselected/late peer %s\n",mac(e.addr).c_str());uint8_t a[6];memcpy(a,e.addr,6);if(ssbt::same(a,target)&&!disconnectPending){disconnectPending=true;disconnectAt=millis();teardownTimedOut=false;}btStep("Reject connection",esp_a2d_source_disconnect(a));break;}
        if(connected)break; // duplicate link notification must not restart an in-flight command
        const bool samePeer=hasSaved&&ssbt::same(saved,e.addr);
        chimeOnConnect=samePeer?s.reconnectChime:s.chime;
        if(!samePeer||compatNoAvrc){s.volume=min(s.volume,20);companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));changed();Serial.println(compatNoAvrc?"[AVRCP] diagnostic software mode: cap initial listening volume at 20%":"[AVRCP] new peer: cap initial listening volume at 20%");}
        a2dpEstablished=true;connected=true;connecting=false;disconnectPending=false;manualStop=false;lastLinkMs=millis()-connectAt;attempts=0;nextRetry=0;btError="None";
        Serial.printf("[BT] Connected to %s\n",targetName.c_str());
        memcpy(saved,e.addr,6);hasSaved=true;savedName=targetName.length()?targetName:mac(saved);
        prefs.putBytes("peer",saved,6);prefs.putString("peername",savedName);rememberPeer(saved,savedName);pauseReconnect(false);logBonds();
        flushAudio=true;syncAudio();startVolumeSession();btStatus="Connected";nextMedia=millis()+200;
      }else if(e.a==ESP_A2D_CONNECTION_STATE_DISCONNECTED){
        if(!ssbt::terminalForTarget(e.addr,target,connected||connecting||disconnectPending))break;
        Serial.printf("[BT-DIAG] attempt end peer=%s authSuccesses=%u a2dpEstablished=%d elapsed=%lu ms\n",mac(e.addr).c_str(),authSuccesses,a2dpEstablished,(unsigned long)(millis()-connectAt));
        if(comparePending&&ssbt::same(e.addr,comparePeer))clearCompare();
        connected=false;connecting=false;disconnectPending=false;streamActive=false;endVolumeSession();stopAudioTest();chimeAt=0;btStatus="Disconnected";lastLink=String("A2DP reason ")+e.b;
        teardownTimedOut=false;settleUntil=millis()+500;authorize(nullptr);
        if(!manualStop&&!sleeping)scheduleRetry();
        if(!nextRetry&&btReady&&!sleeping)setConnectable(false);
      }break;
    case AUDIO_STATE:{Serial.printf("[BT %lu] audio state=%d peer=%s\n",(unsigned long)millis(),e.a,mac(e.addr).c_str());if(!permitted(e.addr))break;bool was=streamActive.load();streamActive=connected && !manualStop && e.a==ESP_A2D_AUDIO_STATE_STARTED;
      if(connected)btStatus=streamActive?"Streaming":"Connected";
      if(streamActive&&!was){Serial.println("[BT] Audio stream started");if(chimeOnConnect){chimeAt=millis()+350;chimeOnConnect=false;}}
      if(!streamActive){chimeAt=0;stopAudioTest();}break;}
    case MEDIA_ACK:Serial.printf("[BT %lu] media ACK cmd=%d status=%d\n",(unsigned long)millis(),e.a,e.b);if(connected&&!manualStop&&!sleeping&&e.a==ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY&&e.b==ESP_A2D_MEDIA_CTRL_ACK_SUCCESS)btStep("Media start",esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START));break;
    case AUTH_RESULT:
      if(comparePending&&ssbt::same(e.addr,comparePeer))clearCompare();
      Serial.printf("[BT %lu] authentication peer=%s status=0x%02x\n",(unsigned long)millis(),mac(e.addr).c_str(),e.a);
      if(e.a==ESP_BT_STATUS_SUCCESS){if(permitted(e.addr)&&ssbt::same(e.addr,target)&&(connecting||connected)){lastAuthAt=millis();++authSuccesses;}if(permitted(e.addr)&&!manualStop)rememberPeer(e.addr,targetName);logBonds();}
      else if(permitted(e.addr)||(nextRetry&&ssbt::same(e.addr,target))){disconnectBT();btError=String("Auth status ")+e.a;toast("Auth failed; retry or forget");}
      break;
    case BOND_REMOVED:
      Serial.printf("[BT] bond removal peer=%s status=%d\n",mac(e.addr).c_str(),e.a);
      if(forgetPending&&forgetIssued&&ssbt::same(e.addr,forgetPeer))finishForget(e.a==ESP_BT_STATUS_SUCCESS);
      break;
    case ACL_UP:case ACL_DOWN:Serial.printf("[BT %lu] ACL %s peer=%s %s=0x%02x handle=%d\n",(unsigned long)millis(),e.kind==ACL_UP?"connect":"disconnect",mac(e.addr).c_str(),e.kind==ACL_UP?"status":"reason",e.a,e.b);if(permitted(e.addr))lastLink=String(e.kind==ACL_UP?"ACL status ":"ACL reason ")+String(e.a,HEX);if(e.kind==ACL_DOWN&&ssbt::same(e.addr,target)&&lastAuthAt){Serial.printf("[BT-DIAG] ACL ended %lu ms after latest successful authentication (loop event times)\n",(unsigned long)(millis()-lastAuthAt));lastAuthAt=0;}if(e.kind==ACL_DOWN&&comparePending&&ssbt::same(e.addr,comparePeer))clearCompare();break;
    case RC_LINK:
      if(!permitted(e.addr))break;
      Serial.printf("[AVRCP] link=%d peer=%s\n",e.a,mac(e.addr).c_str());
      if(e.a){rcLinked=true;memcpy(rcPeer,e.addr,6);rcCapsKnown=false;rcVolumeCap=false;rcSubscribed=false;
        esp_err_t rc=esp_avrc_ct_send_get_rn_capabilities_cmd(nextRcLabel());Serial.printf("[AVRCP] get capabilities: %s\n",esp_err_to_name(rc));
        if(rc!=ESP_OK){rcCapsKnown=true;if(connected&&volSession.active!=ssvolume::Local)volumeFallback("Capability request rejected");}
      }else{rcLinked=false;rcCapsKnown=false;rcVolumeCap=false;rcSubscribed=false;if(connected&&volSession.active!=ssvolume::Local)volumeFallback("AVRCP disconnected");}break;
    case RC_FEATURES:if(permitted(e.addr))Serial.printf("[AVRCP] features=0x%x target=0x%x\n",e.a,e.b);break;
    case RC_CAPS:if(rcLinked&&permitted(rcPeer)){rcCapsKnown=true;rcVolumeCap=e.b!=0;Serial.printf("[AVRCP] caps=0x%x volume=%d\n",e.a,rcVolumeCap);}break;
    case RC_ACK:
      if(sleeping||manualStop||!connected||!rcLinked||!permitted(rcPeer)||!volSession.pending)break;
      Serial.printf("[AVRCP] absolute response wire=%d requested=%d\n",e.a,volSession.sent);
      if(volSession.ack(e.a)){
        // Keep the requested UI step separate from actual hardware quantization.
        // Otherwise a coarse peer rounding 5% back to 0% can trap repeated UP presses.
        rcReason="Confirmed";publishVolume();Serial.printf("[AVRCP] active=native requested=%d%% confirmed=%d%%\n",s.volume,ssvolume::fromWire(e.a));if(!rcSubscribed)subscribeVolume();
      }else volumeFallback("Unexpected volume response");break;
    case RC_NOTIFY:
      if(sleeping||manualStop||!connected||!rcLinked||!permitted(rcPeer)||volSession.active!=ssvolume::Remote)break;
      Serial.printf("[AVRCP] peer volume notification wire=%d\n",e.a);
      rcSubscribed=false;if(volSession.acceptNotification(e.a,s.volume)){volumeFromPeer(e.a);publishVolume();}subscribeVolume();break;
    case SECURITY_REQUEST:Serial.printf("[BT %lu] security request type=%d peer=%s accepted=%d\n",(unsigned long)millis(),e.a,mac(e.addr).c_str(),e.b);break;
  }dirty=true;
}
void serviceBT(){
  BtEvent e;for(unsigned i=0;i<16&&events&&xQueueReceive(events,&e,0)==pdTRUE;++i)handleBt(e);
  uint32_t now=millis();serviceVolume(now);
  if(comparePending&&now-compareAt>=ssbt::CompareTimeoutMs){rejectCompare();disconnectBT();toast("Pairing confirmation timeout");}
  if(sdpPending&&!sdpTimedOut&&now-sdpAt>=ssbt::SdpTimeoutMs){sdpTimedOut=true;btError="SDP timeout; restart";toast(btError);Serial.println("[BT-DIAG] SDP timeout; no further radio operations until result or restart");}
  if(profileAt&&(int32_t)(now-profileAt)>=0){profileAt=0;btError="A2DP ready timeout";btStatus="A2DP timeout";toast(btError);}
  if(chimeAt&&(int32_t)(now-chimeAt)>=0&&playbackTarget.load()>=0){chimeAt=0;if(playbackTarget.load()>0&&streamActive&&!muted&&!audioTestEnabled){chimeRequest++;toast("Connection chime");}}
  if(scanning && now-scanAt>(uint32_t)(s.scanSec+8)*1000){esp_bt_gap_cancel_discovery();scanAt=now;}
  if(connecting&&!comparePending&&!disconnectPending&&int32_t(now-connectDeadline)>=0){btStep("Timed out; disconnect",esp_a2d_source_disconnect(target));disconnectPending=true;disconnectAt=now;btError="Connection timeout";toast("Connection timeout");}
  if(disconnectPending&&now-disconnectAt>5000&&!sleeping&&!teardownTimedOut){
    // Do not start another peer until the old A2DP teardown is confirmed.
    teardownTimedOut=true;streamActive=false;endVolumeSession();authorize(nullptr);nextRetry=0;manualStop=true;pauseReconnect(true);setConnectable(false);
    scanAfterDisconnect=false;switchAfterDisconnect=false;if(forgetPending)finishForget(false);
    lastLink="Disconnect timeout";btStatus="Disconnect timeout";toast("Retry disconnect or restart");
  }
  serviceForget(now);
  if(!sleeping&&!sdpPending&&!forgetPending&&!connected&&!connecting&&!disconnectPending&&!scanning&&(!settleUntil||int32_t(now-settleUntil)>=0)){
    settleUntil=0;
    if(scanAfterDisconnect){scanAfterDisconnect=false;beginScan();}
    else if(switchAfterDisconnect){switchAfterDisconnect=false;chooseDevice(switchDevice);}
    else if(nextRetry&&(int32_t)(now-nextRetry)>=0){nextRetry=0;if(ssbt::retryAllowed(manualStop,reconnectPaused,sleeping,s.reconnect,hasSaved,ssbt::same(target,saved),attempts,s.retries))connectTarget();}
  }
  if(!sleeping&&connected&&!manualStop&&!streamActive&&(int32_t)(now-nextMedia)>=0){nextMedia=now+1500;btStep("Media ready query",esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY));}
  static uint32_t drops=0;if(droppedEvents.load()!=drops){drops=droppedEvents.load();Serial.printf("[BT] event queue drops=%lu\n",(unsigned long)drops);}
}

// UI: short tap scrolls, hold UP selects, hold DOWN goes back.
// No fake patient measurements outside the explicitly labeled DEMO mode.
void setBrightness(){ledcWrite(7,(s.brightness*255)/100);}
void setOrientation(){lcd.setRotation(s.inverted?3:1);lcd.fillScreen(BG);dirty=true;}
String onOff(bool b){return b?"On":"Off";}
String shortText(String v,unsigned n){if(v.length()>n)return v.substring(0,n-1)+"~";return v;}
String volumeText(){return muted?"MUTE":String(s.volume)+"%";}
struct Row{String label,value;};
// Row factories are evaluated only for visible rows. Counting a page never creates Strings.
Row menuRow(int index,int& count){
  switch(page){
    case Page::PairPrep:
      count=2;if(index==0)return {"Start discovery",""};if(index==1)return {"Back",""};return {};
    case Page::Discover:
      count=2+int(devices.size());if(index==1)return {"Back",""};
      if(index==0)return {scanAfterDisconnect?"Cancel pending scan":scanning?"Stop discovery":"Scan again",String(devices.size())};
      if(index>=2&&index<count){const auto& d=devices[index-2];return {shortText(d.name,23),savedPeers.find(d.addr)>=0?String("Saved"):String(d.rssi)+" dB"};}
      return {};
    case Page::SavedPeers:case Page::ForgetPeers:
      if(page==Page::SavedPeers&&savedPeers.count==0){count=2;if(index==0)return {"Pair new device",""};if(index==1)return {"Back",""};return {};}
      count=int(savedPeers.count)+1;if(index==count-1)return {"Back",""};
      if(index>=0&&index<int(savedPeers.count)){const auto& p=savedPeers.peers[index];String label=p.name[0]?String(p.name):mac(p.addr);
        return {shortText(label,23),connected&&!manualStop&&!disconnectPending&&ssbt::same(p.addr,target)?"Active":hasSaved&&ssbt::same(p.addr,saved)?"Last":""};}return {};
    case Page::ConnectProgress:{
      auto stage=connectionStage();count=2;if(index==1)return {"Back",""};
      if(index==0&&sdpResult)return {sdpPending?"SDP in progress":"Connect normally",""};
      if(index==0){
        if(ssbt::wizardSucceeded(stage))return {"Done - listen",""};
        if(ssbt::wizardBusy(stage))return {"Cancel connection",""};
        return {"Retry connection",""};
      }
      return {};
    }
    case Page::Settings: {
      count=8;switch(index){
        case 0:return {"Bluetooth",""};
        case 1:return {"Audio",""};
        case 2:return {"Mode filters",""};
        case 3:return {"Display & controls",""};
        case 4:return {"Power",""};
        case 5:return {"Diagnostics",""};
        case 6:return {"System",""};
        case 7:return {"Exit",""};
        default:return {};
      }
    }
    case Page::Bluetooth: {
      count=6;switch(index){
        case 5:return {"Back",""};
        case 0:return {"Pair new device",""};
        case 1:return {"Connect to existing",String(savedPeers.count)};
        case 2:return {"Disconnect",""};
        case 3:return {"Forget device",""};
        case 4:return {"Bluetooth settings",""};
        default:return {};
      }
    }
    case Page::BtSettings: {
      count=12;switch(index){
        case 10:return {"Compatibility",""};
        case 11:return {"Back",""};
        case 0:return {"Bluetooth power",onOff(s.bt)};
        case 1:return {"Auto reconnect",s.reconnect?(reconnectPaused?"Paused":"On"):"Off"};
        case 2:return {"Scan on first boot",onOff(s.scanBoot)};
        case 3:return {"Scan duration",String(s.scanSec)+" s"};
        case 4:return {"Device filter",s.allDevices?"All":"Audio"};
        case 5:return {"Retry limit",s.retries?String(s.retries):String("Continuous")};
        case 6:return {"Connection chime",onOff(s.chime)};
        case 7:return {"Reconnect chime",onOff(s.reconnectChime)};
        case 8:return {"Play test melody",""};
        case 9:return {"Audio test loop",onOff(audioTestEnabled.load())};
        default:return {};
      }
    }
    case Page::BtCompat:
      count=5;switch(index){
        case 0:return {"SDP next selection",sdpPending?"Busy":onOff(sdpArmed)};
        case 1:return {"AVRCP controller",compatNoAvrc?"Off*":"On*"};
        case 2:return {"SSP comparison",compatCompare?"On*":"Off*"};
        case 3:return {"Portable audio CoD",compatPortableCod?"On*":"Off*"};
        case 4:return {"Back",""};default:return {};
      }
    case Page::SspConfirm:{count=3;switch(index){case 0:return {"Reject",""};case 1:return {"Accept matching code",""};case 2:return {"Back",""};default:return {};}}
    case Page::Audio: {
      count=16;switch(index){
        case 0:return {"Microphone",s.mic?"On*":"Off"};
        case 1:return {"Wideband override",onOff(s.wide)};
        case 2:return {"Gain profile",MODE_NAMES[gainProfile]};
        case 3:return {"Gain +2 dB",String(s.gain[gainProfile])+" dB"};
        case 4:return {"Gain -2 dB",String(s.gain[gainProfile])+" dB"};
        case 5:return {"Gain ceiling",String(s.ceiling)+" dB"};
        case 6:return {"Listening volume",String(s.volume)+"%"};
        case 7:return {"Notification level",String(s.notification)+"%"};
        case 8:return {"Mute",onOff(muted)};
        case 9:return {"Output ceiling","-12 dBFS"};
        case 10:return {"Noise reduction","Off"};
        case 11:return {"Audio test loop",onOff(audioTestEnabled.load())};
        case 12:return {"Volume method",methodName()};
        case 13:return {"Volume active",activeVolumeName()};
        case 14:return {"Software curve",s.volumeCurve?"dB":"Linear"};
        case 15:return {"Back",""};
        default:return {};
      }
    }
    case Page::Modes: {
      count=5;switch(index){
        case 0:return {"Edit mode",MODE_NAMES[s.mode]};
        case 1:return {"High pass",String(s.low[s.mode])+" Hz"};
        case 2:return {"Low pass",String(s.high[s.mode])+" Hz"};
        case 3:return {"Restore filter",""};
        case 4:return {"Back",""};
        default:return {};
      }
    }
    case Page::Display: {
      count=7;switch(index){
        case 0:return {"Brightness",String(s.brightness)+"%"};
        case 1:return {"Rotate 180 deg",onOff(s.inverted)};
        case 2:return {"Reverse buttons",onOff(s.reverse)};
        case 3:return {"Demo display",onOff(s.demo)};
        case 4:return {"Volume popup",onOff(s.volumePopup)};
        case 5:return {"Resolution",s.visualResolution==0?"Low":s.visualResolution==2?"High":"Medium"};
        case 6:return {"Back",""};
        default:return {};
      }
    }
    case Page::Power: {
      count=7;switch(index){
        case 0:return {"Auto power off",onOff(s.autoOff)};
        case 1:return {"Inactivity timeout",String(s.idleMinutes)+" min"};
        case 2:return {"Warning countdown","10 sec"};
        case 3:return {"Warning beeps",onOff(s.powerBeeps)};
        case 4:return {"Reconnect on wake",onOff(s.wakeReconnect)};
        case 5:return {"Power off now",""};
        case 6:return {"Back",""};
        default:return {};
      }
    }
    case Page::Diagnostics: {
      count=31;switch(index){
        case 0:return {"BT status",btStatus};
        case 1:return {"Saved bond",bondStatus};
        case 2:return {"Last link event",lastLink};
        case 3:return {"Connect attempt",String(attempts)};
        case 4:return {"Connect time",String(lastLinkMs)+" ms"};
        case 5:return {"Idle seconds",String((millis()-powerTimer.last)/1000)};
        case 6:return {"Wake cause",String((int)esp_sleep_get_wakeup_cause())};
        case 7:return {"Audio test loop",onOff(audioTestEnabled.load())};
        case 8:return {"BT last error",btError};
        case 9:return {"Wi-Fi driver",wifiInitialized?"Initialized":"Error"};
        case 10:return {"Wi-Fi radio",wifiOff?"OFF":"Unconfirmed"};
        case 11:return {"Wi-Fi error",wifiError};
        case 12:return {"Mic driver",micReady?"Running":micRunning?"Warming":(s.mic?"Error":"Disabled")};
        case 13:return {"Mic error",String(micError.load())};
        case 14:return {"PCM rate","44.1 kHz*"};
        case 15:return {"Input dBFS",micReady?String(inputDb.load()):"--"};
        case 16:return {"Input clips",String(clipCount.load())};
        case 17:return {"Limiter samples",String(limiterCount.load())};
        case 18:return {"Volume method",methodName()};
        case 19:return {"Volume active",activeVolumeName()};
        case 20:return {"AVRCP status",rcReason};
        case 21:return {"AVRCP capability",rcCapsKnown?(rcVolumeCap?"Yes":"No"):"Unknown"};
        case 22:return {"Earbud volume",volSession.confirmed<0?String("Unknown"):String(ssvolume::fromWire(volSession.confirmed))+"%"};
        case 23:return {"Volume pending",volSession.pending?"On":volSession.queued?"Queued":"Off"};
        case 24:return {"Settings rev",String(companionSettings.rev)};
        case 25:return {"Audio underruns",String(underflows.load())};
        case 26:return {"Audio overruns",String(overflows.load())};
        case 27:return {"BT event drops",String(droppedEvents.load())};
        case 28:return {"Free heap",String(ESP.getFreeHeap()/1024)+" KB"};
        case 29:return {"Uptime",String(millis()/1000)+" s"};
        case 30:return {"Back",""};
        default:return {};
      }
    }
    case Page::System: {
      count=6;switch(index){
        case 0:return {"Firmware",FIRMWARE_VERSION};
        case 1:return {"Wi-Fi",wifiOff?"Init / OFF":"Error"};
        case 2:return {"BLE","OFF (fixed)"};
        case 3:return {"Restart",""};
        case 4:return {"Factory reset",""};
        case 5:return {"Back",""};
        default:return {};
      }
    }
    case Page::ConfirmReset: {
      count=2;switch(index){
        case 0:return {"Cancel",""};
        case 1:return {"Erase & reboot",""};
        default:return {};
      }
    }
    case Page::ConfirmForget: {
      count=3;switch(index){
        case 2:return {"Back",""};
        case 0:return {"Cancel",""};
        case 1:return {"Forget device",""};
        default:return {};
      }
    }
    case Page::ConfirmMic: {
      count=2;switch(index){
        case 0:return {"Cancel",""};
        case 1:return {s.mic?"Disable & reboot":"Enable & reboot",""};
        default:return {};
      }
    }
    case Page::ConfirmBT: {
      count=3;switch(index){
        case 2:return {"Back",""};
        case 0:return {"Cancel",""};
        case 1:return {s.bt?"Turn off & reboot":"Turn on & reboot",""};
        default:return {};
      }
    }
    case Page::ConfirmPair: {
      count=3;switch(index){
        case 0:return {sdpArmed?"Probe selected (SDP)":"Connect selected",""};
        case 1:return {"Cancel",""};
        case 2:return {"Back",""};
        default:return {};
      }
    }
    default:count=0;return {};
  }
}
int rowCount(){int count=0;menuRow(-1,count);return count;}
const char* pageTitle(){switch(page){
  case Page::Settings:return "SETTINGS";case Page::Bluetooth:return "BLUETOOTH";case Page::PairPrep:return "PAIR NEW DEVICE";case Page::Discover:return "SELECT DEVICE";
  case Page::BtSettings:return "BT SETTINGS";case Page::BtCompat:return "BT COMPATIBILITY";case Page::SspConfirm:return "CONFIRM BT CODE";case Page::ConnectProgress:return "CONNECTION";
  case Page::Audio:return "AUDIO";case Page::Modes:return "MODE FILTERS";case Page::Display:return "DISPLAY / CONTROLS";
  case Page::Power:return "POWER";case Page::Diagnostics:return "DIAGNOSTICS";case Page::System:return "SYSTEM";case Page::ConfirmReset:return "FACTORY RESET?";
  case Page::SavedPeers:return "CONNECT EXISTING";case Page::ForgetPeers:return "SELECT TO FORGET";case Page::ConfirmForget:return "FORGET DEVICE?";case Page::ConfirmMic:return "CHANGE MIC DRIVER?";case Page::ConfirmBT:return "CHANGE RADIO POWER?";
  case Page::ConfirmPair:return "CONFIRM PAIRING";default:return "";
}}
void back(){switch(page){
  case Page::Home:break;
  case Page::Settings:go(Page::Home);break;
  case Page::PairPrep:case Page::SavedPeers:case Page::ForgetPeers:case Page::BtSettings:go(Page::Bluetooth);break;
  case Page::Discover:cancelDiscoveryWizard();go(Page::PairPrep);break;
  case Page::ConfirmPair:go(Page::Discover);break;
  case Page::ConnectProgress:cancelConnectionWizard();go(wizardOrigin);break;
  case Page::ConfirmForget:go(forgetBack);break;
  case Page::ConfirmBT:case Page::BtCompat:go(Page::BtSettings);break;
  case Page::SspConfirm:rejectCompare();disconnectBT();break;
  case Page::ConfirmMic:go(Page::Audio);break;
  case Page::ConfirmReset:go(Page::System);break;
  default:go(Page::Settings);break;
}}
void restart(){saveNow();streamActive=false;audioMuted=true;delay(80);ESP.restart();}
int cycleValue(int current,const int* vals,int n){for(int i=0;i<n;i++)if(vals[i]>current)return vals[i];return vals[0];}
sscontrol::Result applyCompanionSettings(uint32_t expected,const sscontrol::Edit* edits,size_t n);
void localSet(const char* key,int value){
  companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));
  sscontrol::Edit e{key,value};
  auto rc=applyCompanionSettings(companionSettings.rev,&e,1);
  if(rc!=sscontrol::Result::Ok)toast("Setting rejected");
}
void activate(){
  // All explicit Back rows share the same safe gesture path.
  switch(page){
    case Page::Discover:if(cursor==1){back();return;}break;
    case Page::Bluetooth:case Page::BtSettings:case Page::BtCompat:case Page::PairPrep:case Page::SavedPeers:case Page::ForgetPeers:case Page::ConnectProgress:case Page::ConfirmPair:case Page::ConfirmForget:case Page::ConfirmBT:case Page::SspConfirm:
      if(ssbt::lastBackRow(cursor,rowCount())){back();return;}break;
    default:break;
  }
  switch(page){
    case Page::Settings:{const Page pages[]={Page::Bluetooth,Page::Audio,Page::Modes,Page::Display,Page::Power,Page::Diagnostics,Page::System,Page::Home};go(pages[constrain(cursor,0,7)]);break;}
    case Page::Bluetooth:switch(cursor){
      case 0:go(Page::PairPrep);break;
      case 1:go(Page::SavedPeers);break;
      case 2:disconnectBT();toast("Auto reconnect paused");break;
      case 3:go(Page::ForgetPeers);break;
      case 4:go(Page::BtSettings);break;
    }break;
    case Page::BtSettings:switch(cursor){
      case 0:go(Page::ConfirmBT);break;
      case 1:localSet("auto_reconnect",!s.reconnect);break;
      case 2:localSet("scan_on_first_boot",!s.scanBoot);break;
      case 3:{const int v[]={15,30,60};localSet("scan_seconds",cycleValue(s.scanSec,v,3));break;}
      case 4:localSet("discover_all_devices",!s.allDevices);break;
      case 5:{const int v[]={0,1,3,5,10};localSet("retry_limit",cycleValue(s.retries,v,5));break;}
      case 6:localSet("connection_chime",!s.chime);break;
      case 7:localSet("reconnect_chime",!s.reconnectChime);break;
      case 8:if(!streamActive)toast("Connect earbuds first");else if(muted)toast("Unmute first");else if(audioTestEnabled)toast("Loop already playing");else{chimeRequest++;toast("Playing test melody");}break;
      case 9:toggleAudioTest();break;
      case 10:go(Page::BtCompat);break;
    }break;
    case Page::BtCompat:
#ifdef SUPERSCOPE_SPP_LAB
      toast("Compatibility disabled in SPP lab");break;
#else
      if(cursor==0){if(!btReady||sdpPending||connected||connecting||disconnectPending||scanning||forgetPending||(settleUntil&&int32_t(millis()-settleUntil)<0)){toast("Disconnect first; wait until idle");break;}
        sdpArmed=!sdpArmed;manualStop=true;pauseReconnect(true);nextRetry=0;authorize(nullptr);setConnectable(false);toast(sdpArmed?"Select device to probe SDP":"SDP probe disarmed");}
      else if(cursor==1||cursor==2||cursor==3){if(sdpPending||connected||connecting||disconnectPending||scanning||forgetPending){toast("Disconnect first; wait until idle");break;}
        const char* key=cursor==1?"btnoavrc":cursor==2?"btcompare":"btportcod";bool value=cursor==1?!compatNoAvrc:cursor==2?!compatCompare:!compatPortableCod;
        if(!prefs.putBool(key,value)){toast("Option save failed");break;}pauseReconnect(true);Serial.printf("[BT-DIAG] %s=%d; restarting\n",key,value);restart();}
      break;
#endif
    case Page::SspConfirm:
      if(cursor==1&&ssbt::comparisonAllowed(comparePending,connecting,manualStop,disconnectPending,permitted(comparePeer),ssbt::same(comparePeer,target),sleeping,millis(),compareAt)){esp_err_t rc=esp_bt_gap_ssp_confirm_reply(comparePeer,true);Serial.printf("[BT-DIAG] SSP user accepted: %s\n",esp_err_to_name(rc));clearCompare();connectDeadline=millis()+22000;if(rc!=ESP_OK)disconnectBT();}
      else {rejectCompare();disconnectBT();}break;
    case Page::PairPrep:if(cursor==0)beginScan();break;
    case Page::SavedPeers:if(!savedPeers.count){if(cursor==0)go(Page::PairPrep);}
      else if(cursor>=0&&cursor<int(savedPeers.count))chooseSaved(savedPeers.peers[cursor].addr);break;
    case Page::ForgetPeers:if(forgetPending){toast("Wait for forget");break;}if(cursor>=0&&cursor<int(savedPeers.count)){memcpy(selectedPeer,savedPeers.peers[cursor].addr,6);forgetBack=Page::ForgetPeers;go(Page::ConfirmForget);}break;
    case Page::Discover:if(cursor==0){if(scanAfterDisconnect||scanning)cancelDiscoveryWizard();else beginScan();}
      else if(cursor>=2&&cursor-2<(int)devices.size()){selectedDevice=cursor-2;go(Page::ConfirmPair);}break;
    case Page::ConfirmPair:if(cursor==0&&selectedDevice>=0&&selectedDevice<(int)devices.size())startWizardConnect(devices[selectedDevice],Page::Discover);else back();break;
    case Page::ConnectProgress:{
      auto stage=connectionStage();
      if(cursor!=0)break;
      if(sdpResult){if(!sdpPending)startWizardConnect(wizardDevice,wizardOrigin);break;}
      if(ssbt::wizardSucceeded(stage))go(Page::Home);
      else if(ssbt::wizardBusy(stage)){cancelConnectionWizard();go(wizardOrigin);}
      else startWizardConnect(wizardDevice,wizardOrigin);
      break;
    }
    case Page::Audio:switch(cursor){case 0:go(Page::ConfirmMic);break;
      case 1:localSet("wideband_override",!s.wide);break;
      case 2:gainProfile=wrapIndex(gainProfile+1,MODE_COUNT);break;
      case 3:localSet(sscontrol::schema[20+gainProfile].key,min(s.ceiling,s.gain[gainProfile]+2));break;
      case 4:localSet(sscontrol::schema[20+gainProfile].key,max(0,s.gain[gainProfile]-2));break;
      case 5:{const int v[]={12,18,24,30,40,50,60};localSet("gain_ceiling_db",cycleValue(s.ceiling,v,7));break;}
      case 6:localSet("volume_pct",s.volume>=100?0:min(100,s.volume+5));break;
      case 7:localSet("notification_volume_pct",s.notification>=50?0:min(50,s.notification+5));break;
      case 8:localSet("mute",!muted);break;case 9:toast("Digital limit, not SPL");break;
      case 10:toast("Not implemented in V0.1");break;case 11:toggleAudioTest();break;case 12:localSet("volume_method",(s.volumeMethod+1)%3);break;case 13:toast(rcReason);break;case 14:localSet("software_volume_curve",!s.volumeCurve);break;case 15:back();break;}break;
    case Page::Modes:switch(cursor){case 0:localSet("mode",wrapIndex(s.mode+1,MODE_COUNT));break;
      case 1:{const int v[]={10,20,30,50,100,150};localSet(sscontrol::schema[25+s.mode].key,cycleValue(s.low[s.mode],v,6));break;}
      case 2:{const int v[]={200,500,800,1500,2000,4000,6000,8000};localSet(sscontrol::schema[30+s.mode].key,cycleValue(s.high[s.mode],v,8));break;}
      case 3:{sscontrol::Edit e[]={{sscontrol::schema[25+s.mode].key,DEFAULT_LOW[s.mode]},{sscontrol::schema[30+s.mode].key,DEFAULT_HIGH[s.mode]}};companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));applyCompanionSettings(companionSettings.rev,e,2);break;}
      case 4:back();break;}break;
    case Page::Display:switch(cursor){case 0:localSet("brightness_pct",s.brightness>=100?10:min(100,s.brightness+10));break;
      case 1:localSet("rotate_display",!s.inverted);break;case 2:localSet("reverse_buttons",!s.reverse);break;
      case 3:localSet("demo_display",!s.demo);break;case 4:localSet("volume_popup",!s.volumePopup);break;case 5:localSet("visual_resolution",(s.visualResolution+1)%3);break;case 6:back();break;}break;
    case Page::Power:switch(cursor){case 0:localSet("auto_power_off",!s.autoOff);break;case 1:localSet("idle_minutes",s.idleMinutes%10+1);break;case 3:localSet("warning_beeps",!s.powerBeeps);break;case 4:localSet("reconnect_on_wake",!s.wakeReconnect);break;case 5:startPowerWarning();buttonsResetRequested=true;break;case 6:back();break;}break;
    case Page::Diagnostics:if(cursor==rowCount()-1)back();break;
    case Page::System:if(cursor==3)restart();else if(cursor==4)go(Page::ConfirmReset);else if(cursor==5)back();break;
    case Page::ConfirmBT:if(cursor==1){s.bt=!s.bt;restart();}else back();break;
    case Page::ConfirmMic:if(cursor==1){s.mic=!s.mic;if(s.mic)s.demo=false;restart();}else back();break;
    case Page::ConfirmForget:if(cursor==1){requestForget(selectedPeer);go(Page::ForgetPeers);}else back();break;
    case Page::ConfirmReset:if(cursor==1){streamActive=false;audioMuted=true;disconnectBT();prefs.clear();prefs.putBool("clearbonds",true);delay(80);ESP.restart();}else back();break;
    default:break;
  }dirty=true;
}

TFT_eSprite plot(&lcd);bool plotOK=false;
VolumePopup volumePopup;
void serviceVisualization(uint32_t now){
  static uint32_t token=ssvisual::Off,checkedFaults=0;
  static int lastResolution=-1;
  bool enabled=page==Page::Home&&s.mic&&micReady&&!s.demo&&!audioTestEnabled&&!sleeping&&!powerTimer.warning;
  unsigned mode=enabled?unsigned(s.mode):ssvisual::Off;
  bool wantFFT=enabled&&(mode==1||mode==3);
  if(wantFFT&&!spectrumFFT&&!spectrumAllocFailed){spectrumFFT=new(std::nothrow) ssspectrum::FFT; spectrumAllocFailed=!spectrumFFT;
    if(spectrumAllocFailed)Serial.println("[FFT] scratch unavailable; waveform fallback");}
  if(!micRunning){delete spectrumFFT;spectrumFFT=nullptr;spectrumAllocFailed=false;}
  unsigned view=mode|((wantFFT&&spectrumFFT)?ssvisual::SpectrumFlag:0u);
  uint32_t faults=analysisFaults.load();
  if(view!=(token&15u)||faults!=checkedFaults||lastResolution!=s.visualResolution){token=((token+16u)&~15u)|view;visualToken=token;spectrumHistory.clear(token);checkedFaults=faults;lastResolution=s.visualResolution;}
  spectrumHistory.expire(now);
  if(!spectrumMailbox.available())return;
  if(!ssvisual::isSpectrum(token)||spectrumMailbox.token()!=token||int32_t(now-spectrumMailbox.at())>500){spectrumMailbox.release();return;}
  const unsigned top=mode==3?1500:4000;
  const uint32_t at=spectrumMailbox.at();
  uint32_t start=micros();auto r=spectrumFFT->analyze(spectrumMailbox.data(),top,ssvisual::resolution(s.visualResolution,mode==1).bands);uint32_t fftUs=micros()-start;spectrumMailbox.release();
  // Discard if capture fault occurred during transform.
  if(analysisFaults.load()!=faults||!micReady||!r.varying){spectrumHistory.clear(token);return;}
  spectrumHistory.append(r,at,token);
  static uint32_t lastLog=0;if(now-lastLog>=1000){lastLog=now;Serial.printf("[FFT] peak=%u Hz range=%u Hz cpu=%lu us heap=%u clip=%d\n",r.peakHz,top,(unsigned long)fftUs,unsigned(ESP.getFreeHeap()),r.clipped);}
}

String lastHeader,lastFooter,lastMenu;bool homeValid=false,menuValid=false;
void lineText(const String& v,int x,int y,uint16_t c=WHITE,int font=2){lcd.setTextColor(c,BG);lcd.drawString(v,x,y,font);}
void rightText(const String& v,int x,int y,uint16_t c=WHITE,int font=2){lcd.setTextColor(c,BG);lcd.drawRightString(v,x,y,font);}
// Reuse the single 240x58 8-bit sprite for header, menu rows, graph and footer.
// A cropped push never exposes the off-screen clearing operation.
void pushBand(int y,int h){plot.pushSprite(0,y,0,0,240,h);}
void renderMenu(){
  int count=rowCount();cursor=constrain(cursor,0,max(0,count-1));
  int start=max(0,min(cursor-3,count-5));
  Row visible[5];for(int slot=0;slot<5&&start+slot<count;++slot)visible[slot]=menuRow(start+slot,count);
  if(page==Page::PairPrep){visible[2]={"Put earbuds in pairing mode.",""};visible[3]={"Then select Start discovery.",""};}
  if(page==Page::ForgetPeers&&savedPeers.count==0)visible[1]={"No saved devices",""};
  if(page==Page::ConnectProgress){visible[2]={"Device:", ""};visible[3]={shortText(wizardDevice.name,32),""};}
  String footer="Tap: move | Hold UP: select";
  if(page==Page::PairPrep)footer=sdpArmed?"SDP armed: next selection only":"Put earbuds in pairing mode";
  if(page==Page::Discover)footer=scanAfterDisconnect?"Waiting for old device to disconnect":teardownTimedOut?"Retry disconnect or restart":scanning?"Searching... select your device":devices.empty()?"No devices found; scan again":"Hold UP to select device";
  if(page==Page::SavedPeers&&sdpArmed)footer="SDP armed: select peer to probe";
  if(page==Page::SavedPeers&&savedPeers.count==0)footer="No saved devices; pair a new one";
  if(page==Page::ForgetPeers&&savedPeers.count==0)footer="No saved devices to forget";
  if(page==Page::SspConfirm){char code[7];snprintf(code,sizeof(code),"%06lu",(unsigned long)(compareCode%1000000));visible[3]={String("Code: ")+code,""};visible[4]={shortText(targetName,32),""};footer="Accept only if both codes match";}
  if(page==Page::BtCompat)footer="* Select to change and restart";
  if(page==Page::ConnectProgress){
    auto stage=connectionStage();
    switch(stage){
      case ssbt::WizardStage::Switching:visible[4]={"Switching device...",""};footer="Disconnecting previous device";break;
      case ssbt::WizardStage::StoppingScan:visible[4]={"Stopping discovery...",""};footer="Waiting for inquiry to stop";break;
      case ssbt::WizardStage::Connecting:visible[4]={"Connecting...",""};footer="Connecting / authenticating";break;
      case ssbt::WizardStage::Disconnecting:visible[4]={"Disconnecting...",""};footer=btError=="None"?String("Waiting for disconnect"):btError;break;
      case ssbt::WizardStage::Connected:visible[4]={"Connected - audio pending",""};footer="Connected; waiting for audio";break;
      case ssbt::WizardStage::Streaming:visible[4]={"Audio streaming",""};footer="Connected; audio streaming";break;
      case ssbt::WizardStage::Failed:visible[4]={"Connection failed",""};footer=btError=="None"?String("Connection failed; retry or back"):btError;break;
      case ssbt::WizardStage::TeardownBlocked:visible[4]={"Disconnect timeout",""};footer="Retry connection or restart";break;
    }
  }
  if(page==Page::ConnectProgress&&sdpResult){visible[4]={sdpPending?(sdpTimedOut?"SDP timeout":"SDP probing"):btStatus,""};footer=sdpPending?"Wait for result; restart if stuck":btError;}
  if(page==Page::ConfirmPair&&selectedDevice>=0&&selectedDevice<(int)devices.size())footer=shortText(devices[selectedDevice].name,33);
  if(page==Page::ConfirmForget){int i=savedPeers.find(selectedPeer);footer=shortText(i>=0?String(savedPeers.peers[i].name):mac(selectedPeer),33);}
  if(page==Page::ConfirmMic)footer="Enable only after wiring mic";
  if(page==Page::ConfirmBT)footer="Radio change needs restart";
  if(page==Page::ConfirmReset)footer="Erases settings + BT bonds";
  if(messageUntil&&(int32_t)(messageUntil-millis())>0)footer=message;
  String status=audioTestEnabled.load()?(muted?"TEST MUTE":"TEST ON"):(s.bt?(connected&&!manualStop&&!disconnectPending?"BT OK":btReady?"BT":"BT WAIT"):"BT OFF");
  String signature=String(pageTitle())+"|"+status+"|"+cursor+"|"+footer;
  for(auto &row:visible)signature+="|"+row.label+"="+row.value;
  if(menuValid&&signature==lastMenu)return;
  lastMenu=signature;menuValid=true;homeValid=false;
  if(!plotOK){lcd.fillScreen(BG);lineText(pageTitle(),4,2);lineText("Buffer unavailable",4,119);}
  else{plot.fillSprite(BG);plot.setTextColor(0x6E96,BG);plot.drawString(pageTitle(),5,2,2);plot.setTextColor(DIM,BG);plot.drawRightString(status,235,2,2);plot.drawFastHLine(0,19,240,PANEL);pushBand(0,21);}
  for(int slot=0;slot<5;slot++){
    int i=start+slot,y=21+slot*19;uint16_t bg=i<count&&i==cursor?PANEL:BG;
    String left="",right="";
    if(i<count){left=(i==cursor?"> ":"  ")+visible[slot].label;right=visible[slot].value;}
    else if((page==Page::ConnectProgress&&slot>=2)||(page==Page::PairPrep&&(slot==2||slot==3))||(page==Page::ForgetPeers&&savedPeers.count==0&&slot==1)||(page==Page::SspConfirm&&slot>=3))left=visible[slot].label;
    while(lcd.textWidth(right,2)>105&&right.length())right.remove(right.length()-1);
    int avail=230-lcd.textWidth(right,2)-(right.length()?8:0);
    while(lcd.textWidth(left,2)>avail&&left.length())left.remove(left.length()-1);
    if(plotOK){plot.fillSprite(bg);plot.setTextColor(i==cursor?WHITE:DIM,bg);plot.drawString(left,3,1,2);plot.drawRightString(right,235,1,2);pushBand(y,19);}
    else{lcd.fillRect(0,y,240,19,bg);lcd.setTextColor(i==cursor?WHITE:DIM,bg);lcd.drawString(left,3,y+1,2);lcd.drawRightString(right,235,y+1,2);}
  }
  if(plotOK){plot.fillSprite(BG);plot.setTextColor(DIM,BG);plot.drawString(shortText(footer,39),4,3,1);pushBand(116,19);}
  else lineText(shortText(footer,39),4,119,DIM,1);
}
inline float square(float x){return x*x;}
float fakeWave(int x,int mode,float phase){
  float p=fmodf(x+phase,80.0f);float a=0;
  if(mode==0){a=17*expf(-square((p-14)/4))*sinf(p*2)+10*expf(-square((p-43)/4))*sinf(p*3);}
  else if(mode==1){a=10*square(sinf((x+phase)*.025f))*(sinf(x*1.8f)+.3f*sinf(x*4));}
  else if(mode==2){a=17*expf(-square((p-25)/3))*sinf(p*3);}
  else if(mode==3){a=14*expf(-square((p-28)/12))*sinf(p*2.1f);}
  else a=6*sinf(x*.16f+phase)+5*sinf(x*2.1f);
  return a;
}
uint16_t heat(float v){if(v>.8)return 0xFFE9;if(v>.55)return 0xD544;if(v>.35)return 0x54D2;if(v>.18)return 0x2B4D;return 0x1126;}
void drawLiveSpectrum(const ssvisual::Resolution& res,unsigned height,uint32_t now){
  static constexpr uint16_t palette[]={BG,0x1126,0x2B4D,0x54D2,0xD544,0xFFE9};
  for(unsigned x=0;x<res.columns;++x){const unsigned begin=ssvisual::edge(x,res.columns,ssvisual::Columns),end=ssvisual::edge(x+1,res.columns,ssvisual::Columns);
    const int left=20+ssvisual::edge(x,res.columns,220),right=20+ssvisual::edge(x+1,res.columns,220);
    unsigned runStart=0;uint8_t runColor=0;
    for(unsigned y=0;y<=res.bands;++y){
      const uint8_t color=y==res.bands?0:spectrumHistory.group(begin,end,res.bands-1-y,now);
      if(color==runColor)continue;
      if(runColor){const int top=ssvisual::edge(runStart,res.bands,height),bottom=ssvisual::edge(y,res.bands,height);plot.fillRect(left,top,right-left,bottom-top,palette[runColor]);}
      runStart=y;runColor=color;
    }
  }
}
void drawPhaseStrip(const ssanalysis::Phase& phase){
  if(phase.kind==ssanalysis::NoPhase)return;
  unsigned total=0;for(auto n:phase.ms)total+=n;if(!total)return;
  unsigned sum=0,x=2;
  const uint16_t colors[]={0x5DDB,0x2B4D,0xFE08,0x2448};
  for(unsigned i=0;i<4;++i){sum+=phase.ms[i];unsigned end=2+236u*sum/total;if(end>x)plot.fillRect(x,42,end-x,5,colors[i]);x=end;}
}
// Shared footer renderer for the sprite and direct LCD fallback. A fixed red
// badge is visible for the entire muted session, including during notices.
template<class Surface> void drawHomeFooter(Surface& out,int y,const String& text,bool notice){
  constexpr uint16_t muteBg=0xC000;
  constexpr int muteX=166,muteW=70;
  const uint16_t bg=notice?PANEL:BG;
  out.fillRect(0,y,240,23,bg);
  out.drawFastHLine(0,y+1,240,PANEL);
  out.setTextColor(notice?WHITE:DIM,bg);
  String left=text;
  const int maxWidth=(muted?muteX-8:175);
  while(left.length()&&out.textWidth(left,2)>maxWidth)left.remove(left.length()-1);
  out.drawString(left,4,y+5,2);
  if(muted){
    out.fillRoundRect(muteX,y+3,muteW,18,3,muteBg);
    out.setTextColor(WHITE,muteBg);
    out.drawCentreString("MUTED",muteX+muteW/2,y+4,2);
  }else{
    out.setTextColor(WHITE,bg);
    out.drawRightString(volumeText(),235,y+5,2);
  }
}
void renderHome(){
  uint16_t col=ACCENTS[s.mode];bool demo=s.demo; const bool live=micReady.load(); // explicit demo label even if a mic is connected
  menuValid=false;
  String bt="BT OFF";if(s.bt){if(audioTestEnabled)bt=muted?"TEST MUTE":"BT TEST";else if(streamActive)bt="BT AUDIO";else if(connected)bt="BT OK";else if(connecting)bt=String("BT TRY ")+attempts;else if(nextRetry)bt="BT RETRY";else bt=btReady?"BT READY":"BT WAIT";}
  const char* labels[]={"ACOUSTIC HR EST","RESP RATE EST","CANDIDATE EVENTS","PULSATILE EST","INPUT LEVEL"};
  const char* examples[]={"72 BPM","18 /min","8 events","72 /min","-32 dBFS"};
  String value=demo?String(examples[s.mode]):(s.mode==4&&live?String(inputDb.load())+" dBFS":"--");
  String label=demo?"DEMO DATA":live?"LIVE PCM":s.mic?"PCM WAIT/FAULT":"MIC OFF";
  String detail=live?"MIC ON":s.mic?"NO LIVE PCM":"MIC OFF";
  const auto r=analysisEngine.get();
  bool currentAnalysis=!demo&&live&&(analysisToken.load()&7u)==unsigned(s.mode)&&!audioTestEnabled;
  if(!demo&&live&&s.mode<4){
    if(currentAnalysis){
      if(r.status==ssanalysis::Estimate){value=String(r.rate)+(s.mode==0?" BPM":" /min");label="UNVALIDATED EST";}
      else if(r.status==ssanalysis::Candidates){value=String(r.events)+" events";label=r.rollingSeconds==60?String(r.rollingEvents)+" /60s EST":String(r.seconds)+"s OBS (EST)";}
      else label=r.status==ssanalysis::Invalid?"INPUT INVALID":r.status==ssanalysis::Uncertain?"RATE UNCERTAIN":"COLLECTING PCM";
      detail=ssanalysis::qualityText(r.quality);
      if(s.mode==1&&r.quality==ssanalysis::Usable&&r.seconds>=2&&r.status!=ssanalysis::Invalid)detail=String("OK T:")+r.tonalEvents+" X:"+r.transientEvents+" EST";
    }else label="ANALYSIS PAUSED";
  }
  if(currentAnalysis&&s.mode==4)detail=ssanalysis::qualityText(r.quality);
  String key=String(s.mode)+"|"+bt+"|"+value+"|"+label+"|"+detail+"|"+String(live);
  if(!homeValid||lastHeader!=key){lastHeader=key;
    if(plotOK){plot.fillSprite(BG);plot.setTextColor(col,BG);plot.drawString(MODE_NAMES[s.mode],4,2,2);plot.setTextColor(DIM,BG);plot.drawRightString(bt,235,2,2);plot.drawFastHLine(0,19,240,PANEL);
      plot.drawString(labels[s.mode],4,21,1);plot.setTextColor(WHITE,BG);plot.drawString(value,4,29,4);plot.setTextColor(demo?0xFE08:col,BG);plot.drawRightString(label,235,23,1);plot.setTextColor(DIM,BG);plot.drawRightString(detail,235,36,1);pushBand(0,54);
    }else{lcd.fillRect(0,0,240,54,BG);lineText(MODE_NAMES[s.mode],4,2,col);rightText(bt,235,2,DIM);lineText(value,4,29,WHITE,4);rightText(label,235,23,WHITE,1);rightText(detail,235,36,DIM,1);}
  }
  // Header/footer can refresh immediately; keep the plot at its intended cadence.
  const uint32_t now=millis();
  const bool popup=s.volumePopup&&volumePopup.visible(now);
  static uint32_t graphAt=0;
  static int previousGraph=-1,previousMode=-1,previousVolume=-1,previousResolution=-1;
  static bool previousMute=false;
  const int graph=popup?3:demo?2:live?1:0;
  const bool graphChanged=!homeValid||graph!=previousGraph||s.mode!=previousMode||s.visualResolution!=previousResolution||
      (popup&&(s.volume!=previousVolume||muted!=previousMute));
  const bool drawGraph=graphChanged||((demo||live)&&!popup&&now-graphAt>=150);
  if(drawGraph){graphAt=now;previousGraph=graph;previousMode=s.mode;previousVolume=s.volume;previousMute=muted;previousResolution=s.visualResolution;}
  if(drawGraph&&plotOK){
    plot.fillSprite(BG);
    const auto res=ssvisual::resolution(s.visualResolution,s.mode==1);
    if(popup){
      plot.fillRoundRect(29,0,182,57,6,PANEL);plot.drawRoundRect(29,0,182,57,6,WHITE);
      plot.setTextColor(WHITE,PANEL);plot.drawCentreString("VOLUME",120,3,2);plot.drawCentreString(volumeText(),120,20,4);
      for(int i=0;i<12;i++){bool on=i*100<12*s.volume;plot.fillRect(43+i*13,48,10,5,on?WHITE:DIM);}
    }else if(!demo&&s.mode==1&&live){
      // Fixed-scale spectral colors and fixed-scale pre-gain respiratory RMS history.
      // No normalization to the current breath or display window.
      const bool spectral=ssvisual::isSpectrum(visualToken.load())&&spectrumHistory.valid();
      if(spectral)drawLiveSpectrum(res,24,now);
      plot.setTextColor(DIM,BG);plot.drawString("4k",0,0,1);plot.drawString("0",0,17,1);
      if(!spectral)plot.drawCentreString("FFT WAIT / UNAVAILABLE",120,8,1);
      plot.drawString("0",0,26,1);plot.drawString("-90",0,41,1);
      plot.drawFastHLine(20,47,220,PANEL);plot.drawFastHLine(20,28,220,PANEL);
      plot.drawFastHLine(20,38,220,PANEL);
      int previous=-1,previousX=0;
      for(unsigned i=0;i<res.columns;++i){
        const auto begin=ssvisual::edge(i,res.columns,ssvisual::Columns),end=ssvisual::edge(i+1,res.columns,ssvisual::Columns);
        const uint8_t level=currentAnalysis?breathHistory.group(begin,end,now):ssvisual::BreathHistory::Missing;if(level==ssvisual::BreathHistory::Missing){previous=-1;continue;}
        const int x=20+ssvisual::edge(2*i+1,2*res.columns,220),y=47-int((unsigned(level)*19u+45u)/90u);
        if(previous>=0){plot.drawLine(previousX,previous,x,y,col);if(s.visualResolution==0)plot.drawLine(previousX,previous-1,x,y-1,col);}else plot.drawPixel(x,y,col);previous=y;previousX=x;
      }
      plot.drawString(currentAnalysis&&breathHistory.valid()?"100-2500Hz RMS dBFS / 11s":"BREATH LEVEL WAIT",2,50,1);
    }else if(!demo&&ssvisual::isSpectrum(visualToken.load())){
      if(spectrumHistory.valid()&&live)drawLiveSpectrum(res,48,now);
      plot.setTextColor(DIM,BG);plot.drawString("1.5k",0,0,1);plot.drawString("0",0,41,1);
      plot.drawString(!spectrumHistory.valid()||!live?"FFT WAIT / INVALID":spectrumHistory.clipped()?"RAW FFT - INPUT CLIP":"RAW FFT dBFS (SNAPSHOTS)",14,50,1);
    }else if(demo&&(s.mode==1||s.mode==3)){
      // Synthetic spectrogram only: no classification or real FFT in V0.1.
      float phase=(millis()%8000)/100.0f;
      const unsigned height=s.mode==1?24:48;
      for(unsigned x=0;x<res.columns;++x)for(unsigned y=0;y<res.bands;++y){
        float t=56.f*x/res.columns+phase/3,band=12.f*y/res.bands;float v=.1f+.08f*sinf(t*5.3f+band*3.1f);
        if(s.mode==1){v+=.65f*expf(-square((band-7-.5f*sinf(t*.2f))/.65f))*square(square(sinf(t*.08f)));v+=.7f*expf(-square(fmodf(t,29)-11))*expf(-square((band-6)/5.0f));}
        else v+=.8f*expf(-square((fmodf(t,17)-7)/3))*expf(-square((band-9)/4.0f));
        const int left=20+ssvisual::edge(x,res.columns,220),top=ssvisual::edge(y,res.bands,height);
        plot.fillRect(left,top,20+ssvisual::edge(x+1,res.columns,220)-left,ssvisual::edge(y+1,res.bands,height)-top,heat(v));
      }
      plot.setTextColor(DIM,BG);plot.drawString(s.mode==1?"4k":"1.5k",0,0,1);plot.drawString("0",0,height-7,1);
      if(s.mode==1){int previous=0;plot.drawString("0",0,26,1);plot.drawString("-90",0,41,1);plot.drawFastHLine(20,47,220,PANEL);for(unsigned i=0;i<res.columns;++i){const int x=20+ssvisual::edge(2*i+1,2*res.columns,220);const float t=56.f*i/res.columns+phase/3;int y=47-int(13.f*square(sinf(t*.08f)));if(i)plot.drawLine(20+ssvisual::edge(2*i-1,2*res.columns,220),previous,x,y,col);previous=y;}}
      plot.drawString("DEMO SPECTROGRAM",14,50,1);
    }else{
      int16_t copy[240]={};unsigned count=0;
      if(!demo&&live){portENTER_CRITICAL(&samplesMux);count=liveWave.copy(copy,visualToken.load(),now);portEXIT_CRITICAL(&samplesMux);}
      const bool phase=currentAnalysis&&r.phase.kind==ssanalysis::CardiacCandidate&&count;
      int scale=ssvisual::peakScale(copy,count);int prev=phase?20:24;const int center=prev;
      plot.drawFastHLine(0,center,240,PANEL);for(int x=0;x<240;x+=60)plot.drawFastVLine(x,0,2*center,PANEL);
      const float demoPhase=(millis()%6000)/35.0f;
      int previousX=-1;
      for(unsigned begin=0;begin<240;begin+=res.waveStep){
        const unsigned end=begin+res.waveStep;
        if(!demo&&end<=240-count)continue;
        const int x=int(end-1);
        float a=demo?fakeWave(x,s.mode,demoPhase):ssvisual::groupPeak(copy,std::max(begin,240-count),end)*float(center-3)/scale;
        int y=constrain((int)(center-a),1,2*center-1);
        if(previousX>=0){plot.drawLine(previousX,prev,x,y,col);if(s.visualResolution==0)plot.drawLine(previousX,prev+1,x,y+1,col);}else plot.drawPixel(x,y,col);prev=y;previousX=x;
      }
      plot.setTextColor(DIM,BG);
      if(phase){drawPhaseStrip(r.phase);String text=String("AVG S1?/S2? GAPS ")+r.shortIntervalMs+"/"+r.longIntervalMs+"ms";plot.drawString(text,2,50,1);}
      else {String caption=demo?"DEMO WAVEFORM":!live?(s.mic?"PCM WAIT/FAULT":"NO MICROPHONE"):!count?"PCM WAIT":String("RAW PEAKS +/-")+scale+" (~1s)";plot.drawString(caption,2,50,1);}
    }
    plot.pushSprite(0,54);
  }else if(drawGraph){lcd.fillRect(0,54,240,58,BG);lineText("Graph buffer unavailable",4,70,DIM);}
  String footer=String(s.wide?20:s.low[s.mode])+"-"+String(s.wide?8000:s.high[s.mode])+" Hz";
  if(limiterRecent)footer+=" LIM";
#ifdef SUPERSCOPE_RECORD_LAB
  if(recordWireBusy)footer+=" REC";
#endif
  if(connected)footer+=volSession.active==ssvolume::Remote?" BT":volSession.active==ssvolume::Waiting?" ...":" SW";
  bool notice=messageUntil&&(int32_t)(messageUntil-millis())>0;
  String fkey=footer+"|"+volumeText()+"|"+(notice?message:String());
  if(!homeValid||fkey!=lastFooter){lastFooter=fkey;
    const String& left=notice?message:footer;
    if(plotOK){drawHomeFooter(plot,0,left,notice);pushBand(112,23);}
    else drawHomeFooter(lcd,112,left,notice);
  }
  homeValid=true;
}
void startPowerWarning(){
#ifdef SUPERSCOPE_RECORD_LAB
  recordStop(ssrec::Power);
#endif
  powerTimer.startWarning(millis());warningRequest++;warningEnabled=s.powerBeeps&&streamActive&&!muted;
  volumePopup.cancel();dirty=true;Serial.printf("[POWER %lu] shutdown warning: 10 seconds, audible=%d\n",(unsigned long)millis(),s.powerBeeps&&streamActive&&!muted);
}
void cancelPowerWarning(uint32_t now){powerTimer.activity(now);warningEnabled=false;homeValid=menuValid=false;dirty=true;Serial.println("[POWER] warning cancelled by button");}
void renderPowerWarning(){
  static int prior=-1;int sec=powerTimer.seconds(millis());if(sleeping)sec=-1;
  if(!dirty&&prior==sec)return;prior=sec;homeValid=menuValid=false;
  if(plotOK){plot.fillSprite(BG);plot.setTextColor(0xFE08,BG);plot.drawCentreString(sleeping?"POWERING OFF":"AUTO POWER OFF",120,4,2);pushBand(0,22);
    plot.fillSprite(PANEL);plot.setTextColor(WHITE,PANEL);plot.drawCentreString(sleeping?String("Disconnecting"):String(sec)+" s",120,8,sleeping?2:4);plot.drawCentreString(sleeping?"Saving power":"Press any button to cancel",120,42,1);pushBand(22,58);
    plot.fillSprite(BG);if(!sleeping){plot.drawRect(10,12,220,8,DIM);plot.fillRect(11,13,218*sec/10,6,0xFE08);}pushBand(80,55);
  }else{lcd.fillScreen(BG);lineText("AUTO POWER OFF",20,10);lineText(String(sec)+" s",90,42,WHITE,4);lineText("Press any button to cancel",10,95,WHITE,1);}
}
void beginShutdown(){
#ifdef SUPERSCOPE_RECORD_LAB
  recordStop(ssrec::Power);
#endif
#ifdef SUPERSCOPE_SPP_LAB
  sppLab.revoke(millis(),"shutdown");
#endif
  rejectCompare();sdpArmed=false;authorize(nullptr);sleeping=true;warningEnabled=false;stopAudioTest();saveNow();manualStop=true;nextRetry=0;pendingConnect=false;chimeAt=0;audioMuted=true;shutdownAt=millis();shutdownPhase=1;dirty=true;
  Serial.println("[POWER] saving settings and stopping audio");stopMicRequested=true;
  if(btReady){setConnectable(false);if(scanning)btStep("Sleep cancel scan",esp_bt_gap_cancel_discovery());if(connected&&streamActive)btStep("Sleep media stop",esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_STOP));}
}
void enterSleep(){
  // EXT0 GPIO35 and single-pin EXT1 ALL_LOW GPIO0; both active low.
  esp_err_t a=esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_UP,0);
  esp_err_t b=esp_sleep_enable_ext1_wakeup(1ULL<<PIN_DOWN,ESP_EXT1_WAKEUP_ALL_LOW);
  if(a!=ESP_OK||b!=ESP_OK){Serial.printf("[POWER] wake config failed %s / %s; restarting instead of sleeping\n",esp_err_to_name(a),esp_err_to_name(b));delay(50);ESP.restart();return;}
  rtc_gpio_pullup_en((gpio_num_t)PIN_DOWN);rtc_gpio_pulldown_dis((gpio_num_t)PIN_DOWN);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH,ESP_PD_OPTION_ON);
  // Task owns I2S reads. Never uninstall concurrently. RTC pad takeover
  // stops the external clock even if the task has not acknowledged stop.
  if(micInstalled&&!micRunning)uninstallMic();
  if(micInstalled)Serial.println("[MIC-POWER] driver stop/uninstall unconfirmed; forcing external clock low via RTC mux");
  const bool micSleep=ssmicpower::sleep(micPins);
  Serial.printf("[MIC-POWER] clock RTC low/hold: %s; microphone rail remains powered\n",micSleep?"OK":"ERROR (sleep current unconfirmed)");
  lcd.writecommand(0x28);lcd.writecommand(0x10);delay(120);ledcWrite(7,0);ledcDetachPin(PIN_BL);pinMode(PIN_BL,OUTPUT);digitalWrite(PIN_BL,LOW);
  rtc_gpio_init((gpio_num_t)PIN_BL);rtc_gpio_set_direction((gpio_num_t)PIN_BL,RTC_GPIO_MODE_OUTPUT_ONLY);rtc_gpio_set_level((gpio_num_t)PIN_BL,0);rtc_gpio_hold_en((gpio_num_t)PIN_BL);
  Serial.printf("[POWER] entering deep sleep; wake GPIO%d or GPIO%d; heap=%u\n",PIN_UP,PIN_DOWN,(unsigned)ESP.getFreeHeap());Serial.flush();esp_deep_sleep_start();
}
void servicePower(uint32_t now){
  if(!sleeping){if(!wakeGuard&&s.autoOff&&powerTimer.due(now,s.idleMinutes)){startPowerWarning();return;}if(powerTimer.expired(now))beginShutdown();return;}
#ifdef SUPERSCOPE_SPP_LAB
  if(!sppLab.shutdownReady()&&now-shutdownAt<5500)return;
#endif
  if(shutdownPhase==1&&(!streamActive||now-shutdownAt>=600)){streamActive=false;if(btReady&&(connected||connecting))btStep("Sleep disconnect",esp_a2d_source_disconnect(target));shutdownPhase=2;shutdownAt=now;}
  if(shutdownPhase==2&&((!connected&&!connecting&&!scanning)||now-shutdownAt>=2500)){
    if(rcInitialized){btStep("Sleep AVRCP deinit",esp_avrc_ct_deinit());rcInitialized=false;}
    if(btReady)btStep("Sleep A2DP deinit",esp_a2d_source_deinit());shutdownPhase=3;shutdownAt=now;
  }
  if(shutdownPhase==3&&(!btReady||now-shutdownAt>=1000)){
    if(esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_ENABLED)btStep("Sleep Bluedroid disable",esp_bluedroid_disable());
    if(esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_INITIALIZED)btStep("Sleep Bluedroid deinit",esp_bluedroid_deinit());
    if(esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_ENABLED)btStep("Sleep controller disable",esp_bt_controller_disable());
    if(esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_INITED)btStep("Sleep controller deinit",esp_bt_controller_deinit());
    shutdownPhase=4;
  }
  if(shutdownPhase==4&&digitalRead(PIN_UP)==HIGH&&digitalRead(PIN_DOWN)==HIGH)enterSleep();
}
Buttons buttons;Debounce upDb,downDb;bool menuHoldLock=false;
void processButtons(){
  uint32_t now=millis();const bool rawUp=digitalRead(PIN_UP)==LOW,rawDown=digitalRead(PIN_DOWN)==LOW;
  bool u=upDb.tick(rawUp,now),d=downDb.tick(rawDown,now);
  const bool rawPressed=rawUp||rawDown;
  if(sleeping)return;
  if(wakeGuard){powerTimer.activity(now);if(rawPressed||u||d)wakeReleaseAt=now;else if(now-wakeReleaseAt>=35){wakeGuard=false;buttons.state=Buttons::Idle;powerTimer.activity(now);}return;}
  if(powerTimer.warning){
    // A manual Power off selection is held when warning begins. Consume that initiating hold.
    if(buttonsResetRequested){if(!rawPressed&&!u&&!d){buttonsResetRequested=false;buttons.state=Buttons::Idle;}return;}
    if(rawPressed||u||d){cancelPowerWarning(now);buttons.state=Buttons::WaitRelease;wakeGuard=true;wakeReleaseAt=now;return;}return;
  }
  if(rawPressed||u||d)powerTimer.activity(now);
  if(s.reverse^s.inverted)std::swap(u,d); // follows screen orientation; manual override available
  if(buttonsResetRequested){buttons.state=Buttons::WaitRelease;buttonsResetRequested=false;}
  if(!u&&!d)menuHoldLock=false;
  if(volumePopup.update(u,d,now))dirty=true;
  Gesture g=buttons.tick(u,d,now);if(g==Gesture::None)return;
  if(menuHoldLock&&(g==Gesture::UpHold||g==Gesture::DownHold))return;
  if(g==Gesture::BothHold){if(page==Page::Home){volumePopup.cancel();go(Page::Settings);}else {if(page==Page::SspConfirm){rejectCompare();disconnectBT();}if(page==Page::ConnectProgress)cancelConnectionWizard();scanAfterDisconnect=false;switchAfterDisconnect=false;if(scanning){manualStop=true;pendingConnect=false;esp_bt_gap_cancel_discovery();}go(Page::Home);}return;}
  if(page==Page::Home){
    if(g==Gesture::UpTap||g==Gesture::DownTap){localSet("volume_pct",stepVolume(s.volume,g==Gesture::UpTap?5:-5));if(s.volumePopup)volumePopup.show(g==Gesture::UpTap,u,d,now);dirty=true;}
    else if(g==Gesture::UpHold||g==Gesture::DownHold){localSet("mode",wrapIndex(s.mode+(g==Gesture::UpHold?1:-1),MODE_COUNT));volumePopup.cancel();dirty=true;}
    else if(g==Gesture::BothTap){localSet("mute",!muted);}
    return;
  }
  if(g==Gesture::UpTap||g==Gesture::DownTap){cursor=wrapIndex(cursor+(g==Gesture::UpTap?-1:1),rowCount());dirty=true;}
  else if(g==Gesture::UpHold){menuHoldLock=true;activate();}
  else if(g==Gesture::DownHold){menuHoldLock=true;back();}
  else if(g==Gesture::BothTap){back();}
}

// Common live settings adapter; SPP is enabled only in the dedicated lab build.
// Future authenticated JSON dispatcher must invoke on the main task, never a BT callback.
sscontrol::Result applyCompanionSettings(uint32_t expected,const sscontrol::Edit* edits,size_t n){
  companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));
  sscontrol::Snapshot proposed;
  auto rc=companionSettings.propose(expected,edits,n,proposed,sleeping||powerTimer.warning||wakeGuard);
  if(rc!=sscontrol::Result::Ok)return rc;
  if(sscontrol::equal(companionSettings.state,proposed))return rc;
  Settings before=s;bool oldMute=muted;
  sscontrol::materialize(proposed,s,muted);
  if(!s.volumePopup)volumePopup.cancel();
  if(before.reconnect&&!s.reconnect){nextRetry=0;if(!connected&&!connecting){authorize(nullptr);setConnectable(false);}}
  if(before.brightness!=s.brightness)setBrightness();
  if(before.inverted!=s.inverted){setOrientation();homeValid=menuValid=false;}
  if(before.inverted!=s.inverted||before.reverse!=s.reverse)buttonsResetRequested=true;
  if(oldMute!=muted&&muted)flushAudio=true;
  syncAudio();serviceVolume(millis());
  bool persist=false;for(size_t i=0;i<sscontrol::count;++i)if(sscontrol::schema[i].persistent&&companionSettings.state.value[i]!=proposed.value[i])persist=true;
  if(persist)changed();else dirty=true;
  if(before.volume!=s.volume||before.notification!=s.notification||before.gain[before.mode]!=s.gain[s.mode]||before.mode!=s.mode)
    Serial.printf("[AUDIO] mode=%d manualGain=%d dB volume=%d%% notification=%d%%\n",s.mode,s.gain[s.mode],s.volume,s.notification);
  companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));
  return rc;
}

#ifdef SUPERSCOPE_COMPANION_LAB
// USB bench only. Never enabled in normal firmware or on Bluetooth.
ssapi::UsbLab usbLab;
char labToken[33]={};

void initCompanionLab(){
  uint8_t randomBytes[16];esp_fill_random(randomBytes,sizeof randomBytes);
  for(unsigned i=0;i<16;++i)snprintf(labToken+2*i,3,"%02x",randomBytes[i]);
  Serial.println("[LAB] USB settings test available; send SS ENABLE (bench only)");
#ifdef SUPERSCOPE_SPP_LAB
  Serial.println("[SPP-LAB] v" FIRMWARE_VERSION "; disabled until local USB SPP ARM <phone MAC>; one trial per boot, mic OFF");
#endif
}
#ifdef SUPERSCOPE_SPP_LAB
// Refuse a pre-existing phone bond: a fresh numeric comparison is mandatory.
// Never erase any bond automatically. Fail closed if bond list is unavailable.
bool freshPhone(const uint8_t* peer){
  if(!peer||!hasSaved||!memcmp(peer,saved,6)||!memcmp(peer,target,6))return false;
  int n=esp_bt_gap_get_bond_device_num();if(n<0||n>64)return false;
  esp_bd_addr_t list[64];if(n&&esp_bt_gap_get_bond_device_list(&n,list)!=ESP_OK)return false;
  for(int i=0;i<n;i++)if(!memcmp(peer,list[i],6))return false;
  return true;
}
bool sppBenchSafe(){return btReady&&connected&&streamActive&&!connecting&&!disconnectPending&&!scanning&&!manualStop&&!s.mic&&!micRunning&&!sleeping&&!powerTimer.warning&&!wakeGuard;}
bool sppUsbCommand(const char* line){
  if(strncmp(line,"SPP ",4))return false;
  if(!strcmp(line,"SPP STOP")){sppLab.revoke(millis(),"local USB stop");return true;}
  if(!strncmp(line,"SPP ARM ",8)){
    uint8_t peer[6];
    if(!sppBenchSafe()||!ssapi::parsePeer(line+8,peer)||!freshPhone(peer)||!sppLab.arm(peer,millis()))Serial.println("[SPP-LAB] arm rejected: need stable earbud stream, mic OFF, fresh distinct phone MAC and unused boot");
    return true;
  }
  if(!strncmp(line,"SPP CONFIRM ",12)){
    uint32_t code;
    if(!sppBenchSafe()||!ssapi::parseCode(line+12,code))sppLab.revoke(millis(),"invalid local confirmation");
    else sppLab.confirm(code,millis());
    return true;
  }
  Serial.println("[SPP-LAB] unknown USB command");return true;
}
#endif
void serviceCompanionLab(){
  bool safe=!sleeping&&!powerTimer.warning&&!wakeGuard;
  if(!safe)usbLab.disable();
#ifdef SUPERSCOPE_SPP_LAB
  // A dropped GAP event can hide an authentication/ACL event. Fail closed.
  static uint32_t lastDrops=0;uint32_t drops=droppedEvents.load();
  if(drops!=lastDrops){lastDrops=drops;sppLab.revoke(millis(),"GAP event loss");}
  sppLab.pump(millis(),sppBenchSafe(),labToken,companionSettings,applyCompanionSettings);
#endif
  for(unsigned i=0;i<128&&Serial.available();++i){
    int v=Serial.read();if(v<0)break;
    usbLab.byte(uint8_t(v),safe,labToken,companionSettings,applyCompanionSettings,
      [](const char* json){Serial.print("SS ");Serial.println(json);}
#ifdef SUPERSCOPE_SPP_LAB
      ,sppUsbCommand
#endif
      );
  }
}
#endif

void setup(){
#ifdef SUPERSCOPE_RECORD_LAB
  Serial.setTxBufferSize(4096);Serial.begin(2000000);
#else
  Serial.begin(115200);
#endif
  const bool micPinsOk=micIdlePins();
  delay(60);
  auto cause=esp_sleep_get_wakeup_cause();wokeFromSleep=cause==ESP_SLEEP_WAKEUP_EXT0||cause==ESP_SLEEP_WAKEUP_EXT1;
  Serial.printf("[SYS] reset=%d wake=%d ext1=0x%llx\n",(int)esp_reset_reason(),(int)cause,(unsigned long long)esp_sleep_get_ext1_wakeup_status());
  rtc_gpio_hold_dis((gpio_num_t)PIN_BL);rtc_gpio_deinit((gpio_num_t)PIN_BL);
  rtc_gpio_deinit((gpio_num_t)PIN_UP);rtc_gpio_deinit((gpio_num_t)PIN_DOWN);
  prefs.begin("stetho01",false);load();settingsStore.loaded(s);
  pinMode(PIN_UP,INPUT); // GPIO35 is input-only; board provides external pull-up
  pinMode(PIN_DOWN,INPUT_PULLUP);
  lcd.init();setOrientation();lcd.fillScreen(BG);ledcSetup(7,5000,8);ledcAttachPin(PIN_BL,7);setBrightness();
  plot.setColorDepth(8);plotOK=plot.createSprite(240,58)!=nullptr;
  if(s.mic)audioBuf=xStreamBufferCreate(4096,4); // ~23 ms of stereo PCM, no capture when disabled
  syncAudio();
  lineText("SUPERSCOPE",6,30,0x6E96,4);
#ifdef SUPERSCOPE_RECORD_LAB
  lineText("REC LAB " FIRMWARE_VERSION,6,65,DIM);
#elif defined(SUPERSCOPE_SPECTRUM_LAB)
  lineText("FFT LAB " FIRMWARE_VERSION,6,65,DIM);
#elif defined(SUPERSCOPE_MIC_LAB)
  lineText("MIC LAB " FIRMWARE_VERSION,6,65,DIM);
#else
  lineText("v" FIRMWARE_VERSION " LIVE DSP",6,65,DIM);
#endif
  lineText("Wi-Fi OFF | ECG none",6,85,DIM);
  initWifiOff();
  if(s.bt){if(!initBT()){if(btError=="None")btError="Unknown init error";toast(btError);}}
  else btStatus="Off";
  #ifdef SUPERSCOPE_RECORD_LAB
  Serial.println("[REC-LAB] v" FIRMWARE_VERSION "; USB 2000000 baud, REC START / REC STOP; no SPP or patient use");
  #elif defined(SUPERSCOPE_MIC_LAB)
  Serial.println("[MIC-LAB] v" FIRMWARE_VERSION "; local mic enable only; no SPP/recording; bench use");
#endif
  if(s.mic){if(!micPinsOk||!audioBuf||!startMic())toast("Mic init failed");}
  Serial.printf("Boot: v" FIRMWARE_VERSION " WiFi initialized=%d off=%d; BT=%d; PDM=%d; demo=%d; heap=%u\n",wifiInitialized,wifiOff,s.bt,s.mic,s.demo,(unsigned)ESP.getFreeHeap());
  Serial.printf("[AUDIO] manualGain=%d dB volume=%d%% notification=%d%% ceiling=%d dB\n",s.gain[s.mode],s.volume,s.notification,s.ceiling);
  Serial.printf("[AVRCP] preference=%s softwareCurve=%s\n",methodName(),s.volumeCurve?"dB":"Linear");
  Serial.printf("[UI] user mute=%d volume popup=%d; startup buttons guarded until release\n",muted,s.volumePopup);
  Serial.printf("[POWER] autoOff=%d inactivity=%d min beeps=%d wakeReconnect=%d\n",s.autoOff,s.idleMinutes,s.powerBeeps,s.wakeReconnect);
  companionSettings.observe(sscontrol::capture(s,muted,audioTestEnabled.load()));
  #ifdef SUPERSCOPE_COMPANION_LAB
  initCompanionLab();
#endif
  powerTimer.activity(millis());wakeGuard=true;wakeReleaseAt=millis();dirty=true;
}
void loop(){
  processButtons();serviceBT();uint32_t now=millis();servicePower(now);
  serviceAnalysis(millis());
  serviceMicMetrics();
  serviceVisualization(millis());
#ifdef SUPERSCOPE_RECORD_LAB
  serviceRecordLab(now);
#endif
  uint32_t lim=limiterCount.load();if(lim!=limiterLast){limiterLast=lim;limiterAt=now;limiterRecent=true;}else if(limiterRecent&&now-limiterAt>=1000)limiterRecent=false;
  #ifdef SUPERSCOPE_COMPANION_LAB
  serviceCompanionLab();
#endif
  if(saveAt&&(int32_t)(now-saveAt)>=0)saveNow();
  if(messageUntil&&(int32_t)(now-messageUntil)>=0){messageUntil=0;dirty=true;}
  static uint32_t lastDraw=0;
  bool periodic=(page==Page::Home&&now-lastDraw>=150)||(page==Page::Diagnostics&&now-lastDraw>=1000);
  if(powerTimer.warning||sleeping){renderPowerWarning();dirty=false;}else if(dirty||periodic){if(page==Page::Home)renderHome();else renderMenu();lastDraw=now;dirty=false;}
  delay(5);
}
