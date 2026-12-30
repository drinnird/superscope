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
#include <esp_heap_caps.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <freertos/stream_buffer.h>
#include <freertos/queue.h>
#include <atomic>
#include <vector>
#include "config.h"
#include "logic.h"

// This firmware is a bench prototype, NOT a clinical instrument.
// Wi-Fi driver initialized in NULL mode, never started. Classic BT only.
TFT_eSPI lcd;
Preferences prefs;
constexpr uint16_t BG=0x08A3, PANEL=0x1948, DIM=0x8C71, WHITE=0xFFFF;
const uint16_t ACCENTS[]={0xF410,0x65DF,0xFE08,0xBD5F,0x6E96};
struct Settings {
  bool bt=true, reconnect=true, scanBoot=true, allDevices=true;
  bool chime=true, reconnectChime=true;
  bool demo=true, mic=MIC_ENABLED_DEFAULT, wide=false, reverse=false, inverted=false;
  int scanSec=30, retries=0, brightness=70, mode=0, ceiling=24; // zero = continuous
  bool autoOff=true, powerBeeps=true, wakeReconnect=true;
  int idleMinutes=5;
  int gain[MODE_COUNT]={0,0,0,0,0};
  int low[MODE_COUNT],high[MODE_COUNT];
  Settings(){for(int i=0;i<MODE_COUNT;i++){low[i]=DEFAULT_LOW[i];high[i]=DEFAULT_HIGH[i];}}
} s;
uint8_t saved[6]={}; String savedName; bool hasSaved=false;
uint32_t saveAt=0;
IdlePower powerTimer;
bool sleeping=false, wakeGuard=false, wokeFromSleep=false;
uint32_t wakeReleaseAt=0, shutdownAt=0;
int shutdownPhase=0;
void startPowerWarning();
bool dirty=true, muted=false, buttonsResetRequested=false;
void saveNow(){
  prefs.putBool("bt",s.bt);prefs.putBool("reconn",s.reconnect);prefs.putBool("scanboot",s.scanBoot);
  prefs.putBool("chime",s.chime);prefs.putBool("rechime",s.reconnectChime);
  prefs.putBool("all",s.allDevices);prefs.putBool("demo",s.demo);prefs.putBool("mic",s.mic);
  prefs.putBool("wide",s.wide);prefs.putBool("reverse",s.reverse);prefs.putBool("invert",s.inverted);
  prefs.putInt("scansec",s.scanSec);prefs.putInt("retryv2",s.retries);prefs.putInt("bright",s.brightness);
  prefs.putInt("mode",s.mode);prefs.putInt("ceiling",s.ceiling);
  prefs.putBytes("gain",s.gain,sizeof(s.gain));prefs.putBytes("low",s.low,sizeof(s.low));prefs.putBytes("high",s.high,sizeof(s.high));
  prefs.putBool("autooff",s.autoOff);prefs.putBool("pwbeep",s.powerBeeps);prefs.putBool("wakereconn",s.wakeReconnect);prefs.putInt("idlemin",s.idleMinutes);
  saveAt=0;
}
void changed(){saveAt=millis()+1500;dirty=true;}
void load(){
  s.bt=prefs.getBool("bt",true);s.reconnect=prefs.getBool("reconn",true);s.scanBoot=prefs.getBool("scanboot",true);
  s.chime=prefs.getBool("chime",true);s.reconnectChime=prefs.getBool("rechime",true);
  s.allDevices=prefs.getBool("all",true);s.demo=prefs.getBool("demo",true);s.mic=prefs.getBool("mic",MIC_ENABLED_DEFAULT);
  s.wide=prefs.getBool("wide",false);s.reverse=prefs.getBool("reverse",false);s.inverted=prefs.getBool("invert",false);
  s.scanSec=constrain(prefs.getInt("scansec",30),15,60);s.retries=constrain(prefs.getInt("retryv2",0),0,10);
  s.autoOff=prefs.getBool("autooff",true);s.powerBeeps=prefs.getBool("pwbeep",true);s.wakeReconnect=prefs.getBool("wakereconn",true);s.idleMinutes=constrain(prefs.getInt("idlemin",5),1,10);
  s.brightness=constrain(prefs.getInt("bright",70),10,100);s.mode=constrain(prefs.getInt("mode",0),0,4);
  s.ceiling=constrain(prefs.getInt("ceiling",24),0,30);
  if(prefs.isKey("gain")&&prefs.getBytesLength("gain")==sizeof(s.gain))prefs.getBytes("gain",s.gain,sizeof(s.gain));
  if(prefs.isKey("low")&&prefs.getBytesLength("low")==sizeof(s.low))prefs.getBytes("low",s.low,sizeof(s.low));
  if(prefs.isKey("high")&&prefs.getBytesLength("high")==sizeof(s.high))prefs.getBytes("high",s.high,sizeof(s.high));
  for(int i=0;i<MODE_COUNT;i++){
    s.gain[i]=constrain(s.gain[i],0,min(6,s.ceiling)); // low startup gain
    s.low[i]=constrain(s.low[i],10,150);s.high[i]=constrain(s.high[i],200,8000);
  }
  hasSaved=prefs.isKey("peer")&&prefs.getBytesLength("peer")==6;
  if(hasSaved)prefs.getBytes("peer",saved,6);
  savedName=prefs.isKey("peername")?prefs.getString("peername",""):String();
}
void forgetSaved(){
  if(hasSaved && s.bt)esp_bt_gap_remove_bond_device(saved);
  hasSaved=false;memset(saved,0,6);savedName="";prefs.remove("peer");prefs.remove("peername");
}

// Audio acquisition and DSP. A2DP always receives 44.1 kHz signed 16-bit stereo.
// A disabled microphone never starts I2S. Output is silence except explicit test audio/chimes.
StreamBufferHandle_t audioBuf=nullptr;
std::atomic<bool> micRunning{false}, streamActive{false}, audioMuted{true}, flushAudio{true};
std::atomic<int> cfgLow{20},cfgHigh{800},cfgGain{0},inputDb{-99};
std::atomic<uint32_t> underflows{0},overflows{0},clipCount{0};
std::atomic<int> micError{0};
std::atomic<uint32_t> chimeRequest{0};
std::atomic<bool> audioTestEnabled{false}; // session only; not saved in NVS
std::atomic<bool> warningEnabled{false}, stopMicRequested{false};
std::atomic<uint32_t> warningRequest{0};
AudioTestLoop audioTest; // exclusively owned by the A2DP callback
// Callback owns its playback cursor; control thread only requests a new chime.
uint32_t chimeSeen=0; unsigned chimeFrame=0; bool chimePlaying=false;
portMUX_TYPE samplesMux=portMUX_INITIALIZER_UNLOCKED;
int16_t wave[240]={}; unsigned wavePos=0;
void syncAudio(){
  if(audioMuted.load()!=muted)flushAudio=true;
  cfgLow=s.wide?20:s.low[s.mode];cfgHigh=s.wide?8000:s.high[s.mode];cfgGain=s.gain[s.mode];audioMuted=muted;
}
void audioTask(void*){
  int16_t in[256],out[512]; Biquad hp,lp; int prevLow=-1,prevHigh=-1;
  float gain=1,desired=1;int prevGain=-1;unsigned dec=0;int16_t peak=0;
  while(!stopMicRequested){
    size_t n=0;
    esp_err_t rc=i2s_read(I2S_NUM_0,in,sizeof(in),&n,pdMS_TO_TICKS(30));
    if(rc!=ESP_OK || !n){vTaskDelay(1);continue;}
    int low=cfgLow.load(),high=cfgHigh.load(),g=cfgGain.load();
    if(low!=prevLow||high!=prevHigh){hp.configure(SAMPLE_RATE,low,true);lp.configure(SAMPLE_RATE,high,false);prevLow=low;prevHigh=high;}
    if(g!=prevGain){desired=powf(10,g/20.0f);prevGain=g;}
    float sq=0;unsigned count=n/2;
    for(unsigned i=0;i<count;i++){
      // Analysis uses pre-gain PCM. Listening path has separate filters and gain.
      int16_t raw=in[i];sq+=(float)raw*raw;if(abs((int)raw)>32000)clipCount++;
      if(abs((int)raw)>abs((int)peak))peak=raw;
      if(++dec>=180){portENTER_CRITICAL(&samplesMux);wave[wavePos++%240]=peak;portEXIT_CRITICAL(&samplesMux);dec=0;peak=0;}
      float x=lp.step(hp.step(raw));gain+=(desired-gain)*0.001f;
      int16_t v=limitedPCM(x*gain);out[2*i]=out[2*i+1]=v;
    }
    float rms=sqrtf(sq/count)/32768.0f;
    int db=(int)max(-99.0f,20*log10f(max(rms,0.000011f)));
    inputDb=db;
    if(streamActive && !audioMuted && !audioTestEnabled && audioBuf){
      size_t bytes=count*4;
      // Avoid partial stereo frames: one writer, one reader, aligned buffer sizes.
      if(xStreamBufferSpacesAvailable(audioBuf)>=bytes){if(xStreamBufferSend(audioBuf,out,bytes,0)!=bytes)overflows++;}
      else overflows++;
    }
  }
  micRunning=false;vTaskDelete(nullptr);
}
bool startMic(){
  i2s_config_t c={};c.mode=(i2s_mode_t)(I2S_MODE_MASTER|I2S_MODE_RX|I2S_MODE_PDM);
  c.sample_rate=SAMPLE_RATE;c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  // Soldered documents SEL=GND as right channel; verify on the physical breakout.
  c.channel_format=I2S_CHANNEL_FMT_ONLY_RIGHT;c.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;c.dma_buf_count=4;c.dma_buf_len=256;c.use_apll=false;
  esp_err_t rc=i2s_driver_install(I2S_NUM_0,&c,0,nullptr);
  if(rc!=ESP_OK){micError=rc;return false;}
  i2s_pin_config_t pins={};pins.mck_io_num=I2S_PIN_NO_CHANGE;pins.bck_io_num=I2S_PIN_NO_CHANGE;
  pins.ws_io_num=PIN_PDM_CLK;pins.data_out_num=I2S_PIN_NO_CHANGE;pins.data_in_num=PIN_PDM_DATA;
  rc=i2s_set_pin(I2S_NUM_0,&pins);
  if(rc==ESP_OK)rc=i2s_set_pdm_rx_down_sample(I2S_NUM_0,I2S_PDM_DSR_8S);
  if(rc!=ESP_OK){micError=rc;i2s_driver_uninstall(I2S_NUM_0);return false;}
  micRunning=true;
  if(xTaskCreatePinnedToCore(audioTask,"pdm",4096,nullptr,3,nullptr,1)!=pdPASS){micRunning=false;i2s_driver_uninstall(I2S_NUM_0);micError=-1;return false;}
  micRunning=true;return true;
}
int32_t basePCM(uint8_t* data,int32_t len){
  if(len==-1){flushAudio=true;return 0;}
  if(len<=0||!data)return 0;
  memset(data,0,len);
  bool flushing=flushAudio.exchange(false);
  uint32_t request=chimeRequest.load();
  const bool active=streamActive.load() && !audioMuted.load();
  const bool testing=audioTestEnabled.load() && active;
  if(flushing){chimePlaying=false;audioTest.reset();}
  if(testing){
    // Continuous test takes priority over one-shot chimes and microphone audio.
    chimeSeen=request;chimePlaying=false;
    if(audioBuf){uint8_t trash[128];for(int i=0;i<33;i++)if(!xStreamBufferReceive(audioBuf,trash,sizeof(trash),0))break;}
    audioTest.setGain(cfgGain.load());
    for(int32_t i=0;i+3<len;i+=4){
      int16_t v=audioTest.next(SAMPLE_RATE);
      memcpy(data+i,&v,2);memcpy(data+i+2,&v,2); // identical L/R samples
    }
    return len;
  }
  audioTest.reset();
  if(!streamActive || audioMuted){chimeSeen=request;chimePlaying=false;}
  else if(request!=chimeSeen){chimeSeen=request;chimeFrame=0;chimePlaying=true;}
  if(chimePlaying){
    // Bypass gain, honor mute, use fixed low-level original four-note melody.
    // Drain live PCM during the chime so old audio cannot play afterwards.
    if(audioBuf){uint8_t trash[128];for(int i=0;i<33;i++)if(!xStreamBufferReceive(audioBuf,trash,sizeof(trash),0))break;}
    for(int32_t i=0;i+3<len;i+=4){
      int16_t v=connectionNote(chimeFrame++,SAMPLE_RATE);
      memcpy(data+i,&v,2);memcpy(data+i+2,&v,2);
      if(chimeFrame>=SAMPLE_RATE*82/100){chimePlaying=false;break;}
    }
    return len;
  }
  if(audioBuf){
    if(flushing || !micRunning || audioMuted || !streamActive){ // drain stale audio on mute/disconnect
      uint8_t trash[128];for(int i=0;i<33;i++){if(!xStreamBufferReceive(audioBuf,trash,sizeof(trash),0))break;}return len;
    }
    size_t got=xStreamBufferReceive(audioBuf,data,(size_t)len & ~size_t(3),0);
    if(got<(size_t)len)underflows++;
  }
  return len;
}

// Alert is mixed AFTER the base path (including test loop), never in analysis.
int32_t pcmCallback(uint8_t* data,int32_t len){
  int32_t result=basePCM(data,len);
  static uint32_t seen=0;static unsigned frame=0;
  uint32_t req=warningRequest.load();if(req!=seen){seen=req;frame=0;}
  if(result>0&&warningEnabled&&streamActive&&!audioMuted){
    for(int32_t i=0;i+3<result;i+=4){
      if(frame>=SAMPLE_RATE*215/100)break;
      int16_t a=warningNote(frame++,SAMPLE_RATE),l,r;
      memcpy(&l,data+i,2);memcpy(&r,data+i+2,2);
      l=mixWarning(l,a);r=mixWarning(r,a);memcpy(data+i,&l,2);memcpy(data+i+2,&r,2);
    }
  }
  return result;
}

// Native ESP-IDF 4.4 Bluetooth Classic source. Callbacks post fixed-size events
// to the Arduino loop; all UI, NVS, connection policy lives on that loop.
enum EventKind { FOUND, SCAN_STARTED, SCAN_STOPPED, PROFILE_READY, CONNECTION, AUDIO_STATE, MEDIA_ACK, AUTH_RESULT, ACL_UP, ACL_DOWN, SECURITY_REQUEST, PROFILE_DOWN };
struct BtEvent {EventKind kind; int a=0,b=0;uint8_t addr[6]={};char name[64]={};int rssi=-127;bool audio=false;};
QueueHandle_t events=nullptr;
std::atomic<uint32_t> droppedEvents{0};
portMUX_TYPE peerMux=portMUX_INITIALIZER_UNLOCKED;
uint8_t allowed[6]={};bool allowPeer=false;
void authorize(const uint8_t* a){portENTER_CRITICAL(&peerMux);allowPeer=a!=nullptr;if(a)memcpy(allowed,a,6);portEXIT_CRITICAL(&peerMux);}
bool permitted(const uint8_t* a){portENTER_CRITICAL(&peerMux);bool ok=allowPeer&&memcmp(a,allowed,6)==0;portEXIT_CRITICAL(&peerMux);return ok;}
void post(const BtEvent& e){if(events&&xQueueSend(events,&e,0)!=pdTRUE)droppedEvents++;}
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
      e.audio=((cod>>8)&0x1F)==4 || (cod & ((1UL<<18)|(1UL<<21)|(1UL<<22)));
      post(e);break;}
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:e.kind=p->disc_st_chg.state==ESP_BT_GAP_DISCOVERY_STARTED?SCAN_STARTED:SCAN_STOPPED;post(e);break;
    case ESP_BT_GAP_CFM_REQ_EVT:{e.kind=SECURITY_REQUEST;e.a=1;memcpy(e.addr,p->cfm_req.bda,6);e.b=permitted(e.addr);post(e);esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda,e.b);break;}
    case ESP_BT_GAP_PIN_REQ_EVT:{e.kind=SECURITY_REQUEST;e.a=2;memcpy(e.addr,p->pin_req.bda,6);e.b=permitted(e.addr);post(e);esp_bt_pin_code_t pin={};memset(pin,'0',sizeof(pin));esp_bt_gap_pin_reply(p->pin_req.bda,permitted(p->pin_req.bda),p->pin_req.min_16_digit?16:4,pin);break;}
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
struct Device{uint8_t addr[6];String name;int rssi;bool audio;};
std::vector<Device> devices;
enum class Page { Home, Settings, Bluetooth, Discover, Audio, Display, Modes, Power, Diagnostics, System, ConfirmReset, ConfirmForget, ConfirmMic, ConfirmBT, ConfirmPair };
Page page=Page::Home;int cursor=0;int selectedDevice=-1;
void go(Page p){page=p;cursor=0;dirty=true;}
String message;uint32_t messageUntil=0;
void toast(const String& msg){message=msg;messageUntil=millis()+2600;dirty=true;Serial.println(msg);}
String mac(const uint8_t* a){char b[18];snprintf(b,sizeof(b),"%02X:%02X:%02X:%02X:%02X:%02X",a[0],a[1],a[2],a[3],a[4],a[5]);return String(b);}
bool btReady=false,scanning=false,connecting=false,connected=false,pendingConnect=false,manualStop=false;
uint8_t target[6]={};String targetName;String btStatus="Starting";
uint32_t nextRetry=0,nextMedia=0,connectAt=0,scanAt=0,profileAt=0,chimeAt=0;int attempts=0;
bool wifiInitialized=false,wifiOff=false,chimeOnConnect=false;
String btError="None",wifiError="None",bondStatus="Unknown",lastLink="None";
uint32_t lastLinkMs=0,disconnectAt=0;bool disconnectPending=false;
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
void scheduleRetry(){
  if(sleeping||manualStop||!hasSaved||memcmp(target,saved,6)||!s.reconnect||(s.retries&&attempts>=s.retries)){nextRetry=0;Serial.println("[BT] retry not scheduled (policy/limit/no saved peer)");return;}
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
  esp_bt_io_cap_t capability=ESP_BT_IO_CAP_NONE;
  if(!btStep("SSP config",esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&capability,sizeof(capability))))return false;
  esp_bt_pin_code_t pin={};if(!btStep("PIN config",esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE,0,pin)))return false;
  if(prefs.getBool("clearbonds",false)){clearBonds();prefs.remove("clearbonds");}
  if(!btStep("A2DP callback",esp_a2d_register_callback(a2dpCallback)))return false;
  if(!btStep("PCM callback",esp_a2d_source_register_data_callback(pcmCallback)))return false;
  if(!btStep("A2DP init",esp_a2d_source_init()))return false;
  btStatus="Starting A2DP";profileAt=millis()+8000;return true;
}
void setConnectable(bool enabled){btStep("Connectable policy",esp_bt_gap_set_scan_mode(enabled?ESP_BT_CONNECTABLE:ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE));}
void beginScan(){
  if(!btReady){toast(btError=="None"?String("Bluetooth initializing"):btError);return;}
  if(connected||connecting||disconnectPending){toast("Disconnect first");return;}
  if(scanning){go(Page::Discover);return;}
  devices.clear();manualStop=true;nextRetry=0;authorize(nullptr);setConnectable(false);pendingConnect=false;
  // Inquiry length is in 1.28-second units. Rounded to closest supported value.
  uint8_t units=constrain((int)lroundf(s.scanSec/1.28f),1,48);
  esp_err_t rc=esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,units,0);
  if(!btStep("Start discovery",rc)){toast(btError);return;}
  btError="None";
  scanning=true;scanAt=millis();btStatus="Discovering";go(Page::Discover);
}
void connectTarget(){
  pendingConnect=false;if(!btReady||connected||connecting||sleeping||disconnectPending)return;
  authorize(target);setConnectable(true);connecting=true;connectAt=millis();btStatus="Connecting";dirty=true;
  if(attempts<1000000)attempts++;Serial.printf("[BT %lu] attempt=%d peer=%s name=%s bond=%s\n",(unsigned long)connectAt,attempts,mac(target).c_str(),targetName.c_str(),bondStatus.c_str());
  esp_err_t rc=esp_a2d_source_connect(target);
  if(!btStep("Connect",rc)){connecting=false;btStatus="Connect failed";dirty=true;scheduleRetry();}
}
void chooseDevice(const Device& d){
  memcpy(target,d.addr,6);targetName=d.name;manualStop=false;attempts=0;nextRetry=0;
  if(scanning){pendingConnect=true;esp_bt_gap_cancel_discovery();btStatus="Stopping scan";}
  else connectTarget();go(Page::Home);
}
void reconnectSaved(){
  if(!hasSaved){toast("No saved device");return;}
  if(!btReady||connecting||connected||scanning||disconnectPending){toast("Bluetooth busy");return;}
  memcpy(target,saved,6);targetName=savedName;manualStop=false;attempts=0;nextRetry=0;logBonds();connectTarget();
}
void stopAudioTest(){
  if(audioTestEnabled.exchange(false)){flushAudio=true;dirty=true;Serial.println("[AUDIO] Loop test stopped");}
}
void toggleAudioTest(){
  if(audioTestEnabled.load()){stopAudioTest();toast("Audio test stopped");return;}
  if(!streamActive){toast("Connect earbuds first");return;}
  if(muted){toast("Unmute first");return;}
  flushAudio=true;audioTestEnabled=true;toast("Audio test looping");
}
void disconnectBT(){
  stopAudioTest();
  manualStop=true;nextRetry=0;pendingConnect=false;streamActive=false;chimeAt=0;
  if(btReady)setConnectable(false);
  if(scanning)esp_bt_gap_cancel_discovery();
  if(connected||connecting){btStep("Manual disconnect",esp_a2d_source_disconnect(target));disconnectPending=true;disconnectAt=millis();}
  else authorize(nullptr);
  dirty=true;
}
void handleBt(const BtEvent& e){
  switch(e.kind){
    case PROFILE_READY:btReady=true;profileAt=0;btError="None";btStatus="Ready";Serial.println("[BT] A2DP profile ready");
      logBonds();if(hasSaved&&s.reconnect&&(!wokeFromSleep||s.wakeReconnect)&&!sleeping){memcpy(target,saved,6);targetName=savedName;authorize(target);setConnectable(true);nextRetry=millis()+500;btStatus="Reconnecting";}else if(!hasSaved&&s.scanBoot&&!sleeping)beginScan();break;
    case PROFILE_DOWN:btReady=false;Serial.println("[BT] A2DP profile stopped");break;
    case SCAN_STARTED:Serial.printf("[BT %lu] inquiry started\n",(unsigned long)millis());scanning=true;btStatus="Discovering";break;
    case SCAN_STOPPED:Serial.printf("[BT %lu] inquiry ended; %u devices\n",(unsigned long)millis(),(unsigned)devices.size());scanning=false;if(pendingConnect)connectTarget();else btStatus="Scan complete";break;
    case FOUND:{
      if(!scanning||(!s.allDevices&&!e.audio))break;
      bool exists=false;for(auto &d:devices)if(!memcmp(d.addr,e.addr,6)){if(e.name[0])d.name=e.name;d.rssi=e.rssi;exists=true;break;}
      if(!exists&&devices.size()<24){Serial.printf("[BT] discovered peer=%s name=%s RSSI=%d audioHint=%d\n",mac(e.addr).c_str(),e.name,e.rssi,e.audio);Device d{};memcpy(d.addr,e.addr,6);d.name=e.name[0]?String(e.name):mac(e.addr);d.rssi=e.rssi;d.audio=e.audio;devices.push_back(d);}break;}
    case CONNECTION:
      Serial.printf("[BT %lu] A2DP %s peer=%s reason=%d (%s) permitted=%d elapsed=%lu ms\n",(unsigned long)millis(),connName(e.a),mac(e.addr).c_str(),e.b,e.a==0?(e.b==0?"normal/local-or-remote":"abnormal"):"n/a",permitted(e.addr),(unsigned long)(millis()-connectAt));
      if(e.a==ESP_A2D_CONNECTION_STATE_CONNECTING&&permitted(e.addr)&&!manualStop&&!sleeping){if(!connecting)connectAt=millis();connecting=true;nextRetry=0;btStatus="Connecting";}
      if(e.a==ESP_A2D_CONNECTION_STATE_DISCONNECTING&&permitted(e.addr)){disconnectPending=true;disconnectAt=millis();}
      if(e.a==ESP_A2D_CONNECTION_STATE_CONNECTED){
        if(sleeping||manualStop||!permitted(e.addr)){Serial.printf("[BT] rejecting unselected/late peer %s\n",mac(e.addr).c_str());uint8_t a[6];memcpy(a,e.addr,6);btStep("Reject connection",esp_a2d_source_disconnect(a));break;}
        chimeOnConnect=(hasSaved&&memcmp(saved,e.addr,6)==0)?s.reconnectChime:s.chime;
        connected=true;connecting=false;disconnectPending=false;manualStop=false;lastLinkMs=millis()-connectAt;attempts=0;nextRetry=0;btError="None";
        Serial.printf("[BT] Connected to %s\n",targetName.c_str());
        memcpy(saved,e.addr,6);hasSaved=true;savedName=targetName.length()?targetName:mac(saved);
        prefs.putBytes("peer",saved,6);prefs.putString("peername",savedName);logBonds();
        for(int& g:s.gain)g=min(g,6);flushAudio=true;syncAudio();btStatus="Connected";nextMedia=millis()+200;
      }else if(e.a==ESP_A2D_CONNECTION_STATE_DISCONNECTED){
        if(!permitted(e.addr))break;
        if(!connected&&!connecting&&!disconnectPending&&nextRetry){Serial.println("[BT] duplicate disconnect while waiting to retry");break;}
        connected=false;connecting=false;disconnectPending=false;streamActive=false;stopAudioTest();chimeAt=0;btStatus="Disconnected";lastLink=String("A2DP reason ")+e.b;
        if(manualStop||sleeping)authorize(nullptr);else scheduleRetry();
      }break;
    case AUDIO_STATE:{Serial.printf("[BT %lu] audio state=%d peer=%s\n",(unsigned long)millis(),e.a,mac(e.addr).c_str());if(!permitted(e.addr))break;bool was=streamActive.load();streamActive=connected && !manualStop && e.a==ESP_A2D_AUDIO_STATE_STARTED;
      if(connected)btStatus=streamActive?"Streaming":"Connected";
      if(streamActive&&!was){Serial.println("[BT] Audio stream started");if(chimeOnConnect){chimeAt=millis()+350;chimeOnConnect=false;}}
      if(!streamActive){chimeAt=0;stopAudioTest();}break;}
    case MEDIA_ACK:Serial.printf("[BT %lu] media ACK cmd=%d status=%d\n",(unsigned long)millis(),e.a,e.b);if(connected&&!manualStop&&!sleeping&&e.a==ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY&&e.b==ESP_A2D_MEDIA_CTRL_ACK_SUCCESS)btStep("Media start",esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START));break;
    case AUTH_RESULT:Serial.printf("[BT %lu] authentication peer=%s status=0x%02x\n",(unsigned long)millis(),mac(e.addr).c_str(),e.a);if(e.a!=ESP_BT_STATUS_SUCCESS&&permitted(e.addr)){btError=String("Auth status ")+e.a;toast("Auth failed; check pairing");}else if(e.a==ESP_BT_STATUS_SUCCESS)logBonds();break;
    case ACL_UP:case ACL_DOWN:Serial.printf("[BT %lu] ACL %s peer=%s %s=0x%02x handle=%d\n",(unsigned long)millis(),e.kind==ACL_UP?"connect":"disconnect",mac(e.addr).c_str(),e.kind==ACL_UP?"status":"reason",e.a,e.b);if(permitted(e.addr))lastLink=String(e.kind==ACL_UP?"ACL status ":"ACL reason ")+String(e.a,HEX);break;
    case SECURITY_REQUEST:Serial.printf("[BT %lu] security request type=%d peer=%s accepted=%d\n",(unsigned long)millis(),e.a,mac(e.addr).c_str(),e.b);break;
  }dirty=true;
}
void serviceBT(){
  BtEvent e;while(events&&xQueueReceive(events,&e,0)==pdTRUE)handleBt(e);
  uint32_t now=millis();
  if(profileAt&&(int32_t)(now-profileAt)>=0){profileAt=0;btError="A2DP ready timeout";btStatus="A2DP timeout";toast(btError);}
  if(chimeAt&&(int32_t)(now-chimeAt)>=0){chimeAt=0;if(streamActive&&!muted&&!audioTestEnabled){chimeRequest++;toast("Connection chime");}}
  if(scanning && now-scanAt>(uint32_t)(s.scanSec+8)*1000){esp_bt_gap_cancel_discovery();scanAt=now;}
  if(connecting&&!disconnectPending&&now-connectAt>22000){btStep("Timed out; disconnect",esp_a2d_source_disconnect(target));disconnectPending=true;disconnectAt=now;toast("Connection timeout");}
  if(disconnectPending&&now-disconnectAt>5000&&!sleeping){disconnectPending=false;connecting=false;connected=false;streamActive=false;lastLink="Disconnect timeout";if(manualStop)authorize(nullptr);Serial.println("[BT] disconnect callback timeout; retry after cooldown");scheduleRetry();if(nextRetry)nextRetry=now+10000;}
  if(!sleeping&&nextRetry&&(int32_t)(now-nextRetry)>=0&&!connected&&!connecting&&!scanning&&!disconnectPending){nextRetry=0;memcpy(target,saved,6);targetName=savedName;connectTarget();}
  if(!sleeping&&connected&&!manualStop&&!streamActive&&(int32_t)(now-nextMedia)>=0){nextMedia=now+1500;btStep("Media ready query",esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY));}
  static uint32_t drops=0;if(droppedEvents.load()!=drops){drops=droppedEvents.load();Serial.printf("[BT] event queue drops=%lu\n",(unsigned long)drops);}
}

// UI: short tap scrolls, hold UP selects, hold DOWN goes back.
// No fake patient measurements outside the explicitly labeled DEMO mode.
void setBrightness(){ledcWrite(7,(s.brightness*255)/100);}
void setOrientation(){lcd.setRotation(s.inverted?3:1);lcd.fillScreen(BG);dirty=true;}
String onOff(bool b){return b?"On":"Off";}
String shortText(String v,unsigned n){if(v.length()>n)return v.substring(0,n-1)+"~";return v;}
String gainText(){return muted?"MUTE":String("+")+s.gain[s.mode]+" dB";}
struct Row{String label,value;};
std::vector<Row> rows(){
  switch(page){
    case Page::Settings:return {{"Bluetooth",""},{"Audio",""},{"Mode filters",""},{"Display & controls",""},{"Power",""},{"Diagnostics",""},{"System",""},{"Exit",""}};
    case Page::Bluetooth:return {{"Bluetooth power",onOff(s.bt)},{"Discover devices",""},{"Saved device",hasSaved?shortText(savedName,14):"None"},{"Reconnect saved",""},{"Disconnect",""},{"Forget saved",""},{"Auto reconnect",onOff(s.reconnect)},{"Scan on first boot",onOff(s.scanBoot)},{"Scan duration",String(s.scanSec)+" s"},{"Device filter",s.allDevices?"All":"Audio"},{"Retry limit",s.retries?String(s.retries):String("Continuous")},{"Connection chime",onOff(s.chime)},{"Reconnect chime",onOff(s.reconnectChime)},{"Play test melody",""},{"Audio test loop",onOff(audioTestEnabled.load())},{"Back",""}};
    case Page::Discover:{std::vector<Row> v={{scanning?"Stop discovery":"Scan again",String(devices.size())},{"Back",""}};
      for(auto& d:devices)v.push_back({shortText(d.name,23),String(d.rssi)+" dB"});return v;}
    case Page::Audio:return {{"Microphone",s.mic?"On*":"Off"},{"Wideband override",onOff(s.wide)},{"Gain ceiling",String(s.ceiling)+" dB"},{"Mute",onOff(muted)},{"Output ceiling","-12 dBFS"},{"Noise reduction","Off"},{"Audio test loop",onOff(audioTestEnabled.load())},{"Back",""}};
    case Page::Modes:return {{"Edit mode",MODE_NAMES[s.mode]},{"High pass",String(s.low[s.mode])+" Hz"},{"Low pass",String(s.high[s.mode])+" Hz"},{"Restore filter",""},{"Back",""}};
    case Page::Display:return {{"Brightness",String(s.brightness)+"%"},{"Rotate 180 deg",onOff(s.inverted)},{"Reverse buttons",onOff(s.reverse)},{"Demo display",onOff(s.demo)},{"Back",""}};
    case Page::Power:return {{"Auto power off",onOff(s.autoOff)},{"Inactivity timeout",String(s.idleMinutes)+" min"},{"Warning countdown","10 sec"},{"Warning beeps",onOff(s.powerBeeps)},{"Reconnect on wake",onOff(s.wakeReconnect)},{"Power off now",""},{"Back",""}};
    case Page::Diagnostics:return {{"BT status",btStatus},{"Saved bond",bondStatus},{"Last link event",lastLink},{"Connect attempt",String(attempts)},{"Connect time",String(lastLinkMs)+" ms"},{"Idle seconds",String((millis()-powerTimer.last)/1000)},{"Wake cause",String((int)esp_sleep_get_wakeup_cause())},{"Audio test loop",onOff(audioTestEnabled.load())},{"BT last error",btError},{"Wi-Fi driver",wifiInitialized?"Initialized":"Error"},{"Wi-Fi radio",wifiOff?"OFF":"Unconfirmed"},{"Wi-Fi error",wifiError},{"Mic driver",micRunning?"Running":(s.mic?"Error":"Disabled")},{"Mic error",String(micError.load())},{"PCM rate","44.1 kHz*"},{"Input dBFS",micRunning?String(inputDb.load()):"--"},{"Input clips",String(clipCount.load())},{"Audio underruns",String(underflows.load())},{"Audio overruns",String(overflows.load())},{"BT event drops",String(droppedEvents.load())},{"Free heap",String(ESP.getFreeHeap()/1024)+" KB"},{"Uptime",String(millis()/1000)+" s"},{"Back",""}};
    case Page::System:return {{"Firmware","0.1.4"},{"Wi-Fi",wifiOff?"Init / OFF":"Error"},{"BLE","OFF (fixed)"},{"Restart",""},{"Factory reset",""},{"Back",""}};
    case Page::ConfirmReset:return {{"Cancel",""},{"Erase & reboot",""}};
    case Page::ConfirmForget:return {{"Cancel",""},{"Forget device",""}};
    case Page::ConfirmMic:return {{"Cancel",""},{s.mic?"Disable & reboot":"Enable & reboot",""}};
    case Page::ConfirmBT:return {{"Cancel",""},{s.bt?"Turn off & reboot":"Turn on & reboot",""}};
    case Page::ConfirmPair:return {{"Cancel",""},{"Connect selected",""}};
    default:return {};
  }
}
const char* pageTitle(){switch(page){
  case Page::Settings:return "SETTINGS";case Page::Bluetooth:return "BLUETOOTH";case Page::Discover:return "DISCOVER AUDIO";
  case Page::Audio:return "AUDIO";case Page::Modes:return "MODE FILTERS";case Page::Display:return "DISPLAY / CONTROLS";
  case Page::Power:return "POWER";case Page::Diagnostics:return "DIAGNOSTICS";case Page::System:return "SYSTEM";case Page::ConfirmReset:return "FACTORY RESET?";
  case Page::ConfirmForget:return "FORGET SAVED DEVICE?";case Page::ConfirmMic:return "CHANGE MIC DRIVER?";case Page::ConfirmBT:return "CHANGE RADIO POWER?";
  case Page::ConfirmPair:return "PAIR WITH THIS DEVICE?";default:return "";
}}
void back(){switch(page){
  case Page::Home:break;
  case Page::Settings:go(Page::Home);break;
  case Page::Discover:if(scanning)esp_bt_gap_cancel_discovery();go(Page::Bluetooth);break;
  case Page::ConfirmPair:go(Page::Discover);break;
  case Page::ConfirmBT:case Page::ConfirmForget:go(Page::Bluetooth);break;
  case Page::ConfirmMic:go(Page::Audio);break;
  case Page::ConfirmReset:go(Page::System);break;
  default:go(Page::Settings);break;
}}
void restart(){saveNow();streamActive=false;audioMuted=true;delay(80);ESP.restart();}
int cycleValue(int current,const int* vals,int n){for(int i=0;i<n;i++)if(vals[i]>current)return vals[i];return vals[0];}
void activate(){
  switch(page){
    case Page::Settings:{const Page pages[]={Page::Bluetooth,Page::Audio,Page::Modes,Page::Display,Page::Power,Page::Diagnostics,Page::System,Page::Home};go(pages[constrain(cursor,0,7)]);break;}
    case Page::Bluetooth:switch(cursor){
      case 0:go(Page::ConfirmBT);break;case 1:beginScan();break;
      case 2:toast(hasSaved?savedName:"No saved device");break;
      case 3:reconnectSaved();break;case 4:disconnectBT();break;
      case 5:if(connected||connecting)toast("Disconnect first");else if(hasSaved)go(Page::ConfirmForget);else toast("No saved device");break;
      case 6:s.reconnect=!s.reconnect;if(!s.reconnect){nextRetry=0;if(!connected&&!connecting){authorize(nullptr);setConnectable(false);}}changed();break;
      case 7:s.scanBoot=!s.scanBoot;changed();break;
      case 8:{const int v[]={15,30,60};s.scanSec=cycleValue(s.scanSec,v,3);changed();break;}
      case 9:s.allDevices=!s.allDevices;changed();break;
      case 10:{const int v[]={0,1,3,5,10};s.retries=cycleValue(s.retries,v,5);changed();break;}
      case 11:s.chime=!s.chime;changed();break;
      case 12:s.reconnectChime=!s.reconnectChime;changed();break;
      case 13:if(!streamActive)toast("Connect earbuds first");else if(muted)toast("Unmute first");else if(audioTestEnabled)toast("Loop already playing");else{chimeRequest++;toast("Playing test melody");}break;
      case 14:toggleAudioTest();break;case 15:back();break;}break;
    case Page::Discover:if(cursor==0){if(scanning)esp_bt_gap_cancel_discovery();else beginScan();}
      else if(cursor==1)back();else if(cursor-2<(int)devices.size()){selectedDevice=cursor-2;go(Page::ConfirmPair);}break;
    case Page::ConfirmPair:if(cursor==1&&selectedDevice>=0&&selectedDevice<(int)devices.size())chooseDevice(devices[selectedDevice]);else back();break;
    case Page::Audio:switch(cursor){case 0:go(Page::ConfirmMic);break;case 1:s.wide=!s.wide;syncAudio();changed();break;
      case 2:{const int v[]={12,18,24,30};s.ceiling=cycleValue(s.ceiling,v,4);for(int& g:s.gain)g=min(g,s.ceiling);syncAudio();changed();break;}
      case 3:muted=!muted;syncAudio();dirty=true;break;case 4:toast("Digital limit, not SPL");break;case 5:toast("Not implemented in V0.1");break;case 6:toggleAudioTest();break;case 7:back();break;}break;
    case Page::Modes:switch(cursor){case 0:s.mode=wrapIndex(s.mode+1,MODE_COUNT);break;
      case 1:{const int v[]={10,20,30,50,100,150};s.low[s.mode]=cycleValue(s.low[s.mode],v,6);break;}
      case 2:{const int v[]={200,500,800,1500,2000,4000,6000,8000};s.high[s.mode]=cycleValue(s.high[s.mode],v,8);break;}
      case 3:s.low[s.mode]=DEFAULT_LOW[s.mode];s.high[s.mode]=DEFAULT_HIGH[s.mode];break;
      case 4:back();break;}syncAudio();changed();break;
    case Page::Display:switch(cursor){case 0:s.brightness=s.brightness>=100?10:min(100,s.brightness+10);setBrightness();break;
      case 1:s.inverted=!s.inverted;buttonsResetRequested=true;setOrientation();break;case 2:s.reverse=!s.reverse;buttonsResetRequested=true;break;
      case 3:s.demo=!s.demo;break;case 4:back();break;}changed();break;
    case Page::Power:switch(cursor){case 0:s.autoOff=!s.autoOff;break;case 1:s.idleMinutes=s.idleMinutes%10+1;break;case 3:s.powerBeeps=!s.powerBeeps;break;case 4:s.wakeReconnect=!s.wakeReconnect;break;case 5:startPowerWarning();buttonsResetRequested=true;break;case 6:back();break;}changed();break;
    case Page::Diagnostics:if(cursor==(int)rows().size()-1)back();break;
    case Page::System:if(cursor==3)restart();else if(cursor==4)go(Page::ConfirmReset);else if(cursor==5)back();break;
    case Page::ConfirmBT:if(cursor==1){s.bt=!s.bt;restart();}else back();break;
    case Page::ConfirmMic:if(cursor==1){s.mic=!s.mic;if(s.mic)s.demo=false;restart();}else back();break;
    case Page::ConfirmForget:if(cursor==1){disconnectBT();if(!btReady)prefs.putBool("clearbonds",true);forgetSaved();toast("Saved device removed");}back();break;
    case Page::ConfirmReset:if(cursor==1){streamActive=false;audioMuted=true;disconnectBT();prefs.clear();prefs.putBool("clearbonds",true);delay(80);ESP.restart();}else back();break;
    default:break;
  }dirty=true;
}

TFT_eSprite plot(&lcd);bool plotOK=false;
VolumePopup volumePopup;
String lastHeader,lastFooter,lastMenu;bool homeValid=false,menuValid=false;
void lineText(const String& v,int x,int y,uint16_t c=WHITE,int font=2){lcd.setTextColor(c,BG);lcd.drawString(v,x,y,font);}
void rightText(const String& v,int x,int y,uint16_t c=WHITE,int font=2){lcd.setTextColor(c,BG);lcd.drawRightString(v,x,y,font);}
// Reuse the single 240x58 8-bit sprite for header, menu rows, graph and footer.
// A cropped push never exposes the off-screen clearing operation.
void pushBand(int y,int h){plot.pushSprite(0,y,0,0,240,h);}
void renderMenu(){
  auto v=rows();cursor=constrain(cursor,0,max(0,(int)v.size()-1));
  int start=max(0,min(cursor-3,(int)v.size()-5));
  String footer="Tap: move | Hold UP: select";
  if(page==Page::Discover)footer=scanning?"Put earbuds in pairing mode":"Hold UP to select device";
  if(page==Page::ConfirmPair&&selectedDevice>=0&&selectedDevice<(int)devices.size())footer=shortText(devices[selectedDevice].name,33);
  if(page==Page::ConfirmMic)footer="Enable only after wiring mic";
  if(page==Page::ConfirmBT)footer="Radio change needs restart";
  if(page==Page::ConfirmReset)footer="Erases settings + BT bonds";
  if(messageUntil&&(int32_t)(messageUntil-millis())>0)footer=message;
  String status=audioTestEnabled.load()?(muted?"TEST MUTE":"TEST ON"):(s.bt?(connected?"BT OK":btReady?"BT":"BT WAIT"):"BT OFF");
  String signature=String(pageTitle())+"|"+status+"|"+cursor+"|"+footer;
  for(auto &row:v)signature+="|"+row.label+"="+row.value;
  if(menuValid&&signature==lastMenu)return;
  lastMenu=signature;menuValid=true;homeValid=false;
  if(!plotOK){lcd.fillScreen(BG);lineText(pageTitle(),4,2);lineText("Buffer unavailable",4,119);}
  else{plot.fillSprite(BG);plot.setTextColor(0x6E96,BG);plot.drawString(pageTitle(),5,2,2);plot.setTextColor(DIM,BG);plot.drawRightString(status,235,2,2);plot.drawFastHLine(0,19,240,PANEL);pushBand(0,21);}
  for(int slot=0;slot<5;slot++){
    int i=start+slot,y=21+slot*19;uint16_t bg=i==cursor?PANEL:BG;
    String left="",right="";
    if(i<(int)v.size()){left=(i==cursor?"> ":"  ")+v[i].label;right=v[i].value;}
    while(lcd.textWidth(right,2)>105&&right.length())right.remove(right.length()-1);
    int avail=230-lcd.textWidth(right,2)-(right.length()?8:0);
    while(lcd.textWidth(left,2)>avail&&left.length())left.remove(left.length()-1);
    if(plotOK){plot.fillSprite(bg);plot.setTextColor(i==cursor?WHITE:DIM,bg);plot.drawString(left,3,1,2);plot.drawRightString(right,235,1,2);pushBand(y,19);}
    else{lcd.fillRect(0,y,240,19,bg);lcd.setTextColor(i==cursor?WHITE:DIM,bg);lcd.drawString(left,3,y+1,2);lcd.drawRightString(right,235,y+1,2);}
  }
  if(plotOK){plot.fillSprite(BG);plot.setTextColor(DIM,BG);plot.drawString(shortText(footer,39),4,3,1);pushBand(116,19);}
  else lineText(shortText(footer,39),4,119,DIM,1);
}
float fakeWave(int x,int mode,float phase){
  float p=fmodf(x+phase,80.0f);float a=0;
  if(mode==0){a=17*expf(-powf((p-14)/4,2))*sinf(p*2)+10*expf(-powf((p-43)/4,2))*sinf(p*3);}
  else if(mode==1){a=10*powf(sinf((x+phase)*.025f),2)*(sinf(x*1.8f)+.3f*sinf(x*4));}
  else if(mode==2){a=17*expf(-powf((p-25)/3,2))*sinf(p*3);}
  else if(mode==3){a=14*expf(-powf((p-28)/12,2))*sinf(p*2.1f);}
  else a=6*sinf(x*.16f+phase)+5*sinf(x*2.1f);
  return a;
}
uint16_t heat(float v){if(v>.8)return 0xFFE9;if(v>.55)return 0xD544;if(v>.35)return 0x54D2;if(v>.18)return 0x2B4D;return 0x1126;}
void renderHome(){
  uint16_t col=ACCENTS[s.mode];bool demo=s.demo; // explicit demo label even if a mic is connected
  menuValid=false;
  String bt="BT OFF";if(s.bt){if(audioTestEnabled)bt=muted?"TEST MUTE":"BT TEST";else if(streamActive)bt="BT AUDIO";else if(connected)bt="BT OK";else if(connecting)bt=String("BT TRY ")+attempts;else if(nextRetry)bt="BT RETRY";else bt=btReady?"BT READY":"BT WAIT";}
  const char* labels[]={"ACOUSTIC HR","RESP RATE","EVENTS / 1 MIN","ACOUSTIC RATE","INPUT LEVEL"};
  const char* examples[]={"72 BPM","18 /min","8 events","72 /min","-32 dBFS"};
  String value=demo?String(examples[s.mode]):(s.mode==4&&micRunning?String(inputDb.load())+" dBFS":"--");
  String label=demo?"DEMO DATA":micRunning?"LIVE PCM":"MIC OFF";
  String key=String(s.mode)+"|"+bt+"|"+value+"|"+label+"|"+String(micRunning.load());
  if(!homeValid||lastHeader!=key){lastHeader=key;
    if(plotOK){plot.fillSprite(BG);plot.setTextColor(col,BG);plot.drawString(MODE_NAMES[s.mode],4,2,2);plot.setTextColor(DIM,BG);plot.drawRightString(bt,235,2,2);plot.drawFastHLine(0,19,240,PANEL);
      plot.drawString(labels[s.mode],4,21,1);plot.setTextColor(WHITE,BG);plot.drawString(value,4,29,4);plot.setTextColor(demo?0xFE08:col,BG);plot.drawRightString(label,235,23,1);plot.setTextColor(DIM,BG);plot.drawRightString(micRunning?"MIC ON":"MIC OFF",235,36,1);pushBand(0,54);
    }else{lcd.fillRect(0,0,240,54,BG);lineText(MODE_NAMES[s.mode],4,2,col);rightText(bt,235,2,DIM);lineText(value,4,29,WHITE,4);rightText(label,235,23,WHITE,1);}
  }
  if(plotOK){
    plot.fillSprite(BG);
    if(volumePopup.visible(millis())){
      plot.fillRoundRect(29,0,182,57,6,PANEL);plot.drawRoundRect(29,0,182,57,6,WHITE);
      plot.setTextColor(WHITE,PANEL);plot.drawCentreString("VOLUME",120,3,2);plot.drawCentreString(gainText(),120,20,4);
      for(int i=0;i<12;i++){bool on=s.ceiling>0&&i* s.ceiling<12*s.gain[s.mode];plot.fillRect(43+i*13,48,10,5,on?WHITE:DIM);}
    }else if(demo&&(s.mode==1||s.mode==3)){
      // Synthetic spectrogram only: no classification or real FFT in V0.1.
      float phase=(millis()%8000)/100.0f;
      for(int x=0;x<56;x++)for(int y=0;y<12;y++){
        float t=x+phase/3;float v=.1f+.08f*sinf(t*5.3f+y*3.1f);
        if(s.mode==1){v+=.65f*expf(-powf((y-7-.5f*sinf(t*.2f))/.65f,2))*powf(sinf(t*.08f),4);v+=.7f*expf(-powf(fmodf(t,29)-11,2))*expf(-powf((y-6)/5.0f,2));}
        else v+=.8f*expf(-powf((fmodf(t,17)-7)/3,2))*expf(-powf((y-9)/4.0f,2));
        plot.fillRect(14+x*4,y*4,4,4,heat(v));
      }
      plot.setTextColor(DIM,BG);plot.drawString(s.mode==1?"4k":"1k",0,0,1);plot.drawString("0",0,41,1);
      plot.drawString("DEMO SPECTROGRAM",14,50,1);
    }else{
      plot.drawFastHLine(0,24,240,PANEL);for(int x=0;x<240;x+=60)plot.drawFastVLine(x,0,48,PANEL);
      int16_t copy[240];unsigned pos=0;
      if(!demo&&micRunning){portENTER_CRITICAL(&samplesMux);memcpy(copy,wave,sizeof(copy));pos=wavePos;portEXIT_CRITICAL(&samplesMux);}
      int prev=24;
      for(int x=0;x<240;x++){
        float a=demo?fakeWave(x,s.mode,(millis()%6000)/35.0f):micRunning?copy[(pos+x)%240]*20.0f/32768.0f:0;
        int y=constrain((int)(24-a),1,47);if(x)plot.drawLine(x-1,prev,x,y,col);prev=y;
      }
      plot.setTextColor(DIM,BG);plot.drawString(demo?"DEMO WAVEFORM":micRunning?"RAW PCM PEAKS (~1s)":"NO MICROPHONE",2,50,1);
    }
    plot.pushSprite(0,54);
  }else{lcd.fillRect(0,54,240,58,BG);lineText("Graph buffer unavailable",4,70,DIM);}
  String footer=String(s.wide?20:s.low[s.mode])+"-"+String(s.wide?8000:s.high[s.mode])+" Hz";
  bool notice=messageUntil&&(int32_t)(messageUntil-millis())>0;
  String fkey=footer+"|"+gainText()+"|"+(notice?message:String());
  if(!homeValid||fkey!=lastFooter){lastFooter=fkey;
    if(plotOK){plot.fillSprite(notice?PANEL:BG);plot.drawFastHLine(0,1,240,PANEL);plot.setTextColor(WHITE,notice?PANEL:BG);
      if(notice)plot.drawString(shortText(message,35),4,6,2);else{plot.setTextColor(DIM,BG);plot.drawString(footer,4,5,2);plot.setTextColor(WHITE,BG);plot.drawRightString(gainText(),235,5,2);}pushBand(112,23);
    }else{lcd.fillRect(0,112,240,23,BG);lineText(footer,4,117,DIM);rightText(gainText(),235,117,WHITE);}
  }
  homeValid=true;
}
void startPowerWarning(){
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
  sleeping=true;warningEnabled=false;stopAudioTest();saveNow();manualStop=true;nextRetry=0;pendingConnect=false;chimeAt=0;audioMuted=true;shutdownAt=millis();shutdownPhase=1;dirty=true;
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
  if(s.mic&&!micRunning&&micError==0){esp_err_t rc=i2s_driver_uninstall(I2S_NUM_0);Serial.printf("[POWER] I2S uninstall: %s\n",esp_err_to_name(rc));pinMode(PIN_PDM_CLK,OUTPUT);digitalWrite(PIN_PDM_CLK,LOW);}
  lcd.writecommand(0x28);lcd.writecommand(0x10);delay(120);ledcWrite(7,0);ledcDetachPin(PIN_BL);pinMode(PIN_BL,OUTPUT);digitalWrite(PIN_BL,LOW);
  rtc_gpio_init((gpio_num_t)PIN_BL);rtc_gpio_set_direction((gpio_num_t)PIN_BL,RTC_GPIO_MODE_OUTPUT_ONLY);rtc_gpio_set_level((gpio_num_t)PIN_BL,0);rtc_gpio_hold_en((gpio_num_t)PIN_BL);
  Serial.printf("[POWER] entering deep sleep; wake GPIO%d or GPIO%d; heap=%u\n",PIN_UP,PIN_DOWN,(unsigned)ESP.getFreeHeap());Serial.flush();esp_deep_sleep_start();
}
void servicePower(uint32_t now){
  if(!sleeping){if(!wakeGuard&&s.autoOff&&powerTimer.due(now,s.idleMinutes)){startPowerWarning();return;}if(powerTimer.expired(now))beginShutdown();return;}
  if(shutdownPhase==1&&(!streamActive||now-shutdownAt>=600)){streamActive=false;if(btReady&&(connected||connecting))btStep("Sleep disconnect",esp_a2d_source_disconnect(target));shutdownPhase=2;shutdownAt=now;}
  if(shutdownPhase==2&&((!connected&&!connecting&&!scanning)||now-shutdownAt>=2500)){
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
  uint32_t now=millis();bool u=upDb.tick(digitalRead(PIN_UP)==LOW,now),d=downDb.tick(digitalRead(PIN_DOWN)==LOW,now);
  const bool rawPressed=digitalRead(PIN_UP)==LOW||digitalRead(PIN_DOWN)==LOW;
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
  if(g==Gesture::BothHold){if(page==Page::Home){volumePopup.cancel();go(Page::Settings);}else {if(scanning){manualStop=true;pendingConnect=false;esp_bt_gap_cancel_discovery();}go(Page::Home);}return;}
  if(page==Page::Home){
    if(g==Gesture::UpTap||g==Gesture::DownTap){s.mode=wrapIndex(s.mode+(g==Gesture::UpTap?1:-1),MODE_COUNT);volumePopup.cancel();changed();}
    else if(g==Gesture::UpHold||g==Gesture::DownHold){s.gain[s.mode]=constrain(s.gain[s.mode]+(g==Gesture::UpHold?2:-2),0,s.ceiling);volumePopup.show(g==Gesture::UpHold,u,d,now);changed();}
    else if(g==Gesture::BothTap){muted=!muted;dirty=true;}
    syncAudio();return;
  }
  if(g==Gesture::UpTap||g==Gesture::DownTap){cursor=wrapIndex(cursor+(g==Gesture::UpTap?-1:1),rows().size());dirty=true;}
  else if(g==Gesture::UpHold){menuHoldLock=true;activate();}
  else if(g==Gesture::DownHold){menuHoldLock=true;back();}
  else if(g==Gesture::BothTap){back();}
}

void setup(){
  Serial.begin(115200);delay(60);
  auto cause=esp_sleep_get_wakeup_cause();wokeFromSleep=cause==ESP_SLEEP_WAKEUP_EXT0||cause==ESP_SLEEP_WAKEUP_EXT1;
  Serial.printf("[SYS] reset=%d wake=%d ext1=0x%llx\n",(int)esp_reset_reason(),(int)cause,(unsigned long long)esp_sleep_get_ext1_wakeup_status());
  rtc_gpio_hold_dis((gpio_num_t)PIN_BL);rtc_gpio_deinit((gpio_num_t)PIN_BL);
  rtc_gpio_deinit((gpio_num_t)PIN_UP);rtc_gpio_deinit((gpio_num_t)PIN_DOWN);
  prefs.begin("stetho01",false);load();
  pinMode(PIN_UP,INPUT); // GPIO35 is input-only; board provides external pull-up
  pinMode(PIN_DOWN,INPUT_PULLUP);
  lcd.init();setOrientation();lcd.fillScreen(BG);ledcSetup(7,5000,8);ledcAttachPin(PIN_BL,7);setBrightness();
  plot.setColorDepth(8);plotOK=plot.createSprite(240,58)!=nullptr;
  audioBuf=xStreamBufferCreate(4096,4); // ~23 ms of stereo PCM, no capture when disabled
  syncAudio();
  lineText("SUPERSCOPE",6,30,0x6E96,4);lineText("V0.1.4 POWER TEST",6,65,DIM);lineText("Wi-Fi OFF | ECG none",6,85,DIM);
  initWifiOff();
  if(s.bt){if(!initBT()){if(btError=="None")btError="Unknown init error";toast(btError);}}
  else btStatus="Off";
  if(s.mic){if(!audioBuf||!startMic())toast("Mic init failed");}
  Serial.printf("Boot: v0.1.4 WiFi initialized=%d off=%d; BT=%d; PDM=%d; demo=%d; heap=%u\n",wifiInitialized,wifiOff,s.bt,s.mic,s.demo,(unsigned)ESP.getFreeHeap());
  Serial.printf("[POWER] autoOff=%d inactivity=%d min beeps=%d wakeReconnect=%d\n",s.autoOff,s.idleMinutes,s.powerBeeps,s.wakeReconnect);
  powerTimer.activity(millis());wakeGuard=wokeFromSleep;wakeReleaseAt=millis();dirty=true;
}
void loop(){
  processButtons();serviceBT();uint32_t now=millis();servicePower(now);
  if(saveAt&&(int32_t)(now-saveAt)>=0)saveNow();
  if(messageUntil&&(int32_t)(now-messageUntil)>=0){messageUntil=0;dirty=true;}
  static uint32_t lastDraw=0;
  bool periodic=(page==Page::Home&&now-lastDraw>=150)||(page==Page::Diagnostics&&now-lastDraw>=1000);
  if(powerTimer.warning||sleeping){renderPowerWarning();dirty=false;}else if(dirty||periodic){if(page==Page::Home)renderHome();else renderMenu();lastDraw=now;dirty=false;}
  delay(5);
}
