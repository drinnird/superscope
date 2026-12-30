#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "config.h"
// v0.1.5 settings: persistent manual gain and independent listening/notification levels.
constexpr bool DEFAULT_USER_MUTE=false;
struct Settings {
  bool bt=true, reconnect=true, scanBoot=true, allDevices=true;
  bool chime=true, reconnectChime=true;
  bool volumePopup=true;
  int visualResolution=1; // Low, Medium (default), High
  bool demo=true, mic=MIC_ENABLED_DEFAULT, wide=false, reverse=false, inverted=false;
  int scanSec=30, retries=0, brightness=70, mode=0, ceiling=24; // zero = continuous
  bool autoOff=true, powerBeeps=true, wakeReconnect=true;
  int idleMinutes=5;
  int volume=20, notification=30, volumeMethod=0, volumeCurve=0;
  int gain[MODE_COUNT]={20,20,20,20,20};
  int low[MODE_COUNT],high[MODE_COUNT];
  Settings(){for(int i=0;i<MODE_COUNT;i++){low[i]=DEFAULT_LOW[i];high[i]=DEFAULT_HIGH[i];}}
};
namespace sscontrol {
enum class Policy : uint8_t { Live, ConfirmReboot, ActionOnly };
enum class Result : uint8_t { Ok, Stale, Unknown, Duplicate, Invalid, ConfirmRequired, UseAction, Busy };
struct Descriptor {const char* key; int min,max; bool boolean, persistent; Policy policy;};
constexpr Descriptor schema[]={
  {"bluetooth_enabled",0,1,true,true,Policy::ConfirmReboot},
  {"microphone_enabled",0,1,true,true,Policy::ConfirmReboot},
  {"auto_reconnect",0,1,true,true,Policy::Live},
  {"scan_on_first_boot",0,1,true,true,Policy::Live},
  {"discover_all_devices",0,1,true,true,Policy::Live},
  {"connection_chime",0,1,true,true,Policy::Live},
  {"reconnect_chime",0,1,true,true,Policy::Live},
  {"demo_display",0,1,true,true,Policy::Live},
  {"wideband_override",0,1,true,true,Policy::Live},
  {"reverse_buttons",0,1,true,true,Policy::Live},
  {"rotate_display",0,1,true,true,Policy::Live},
  {"auto_power_off",0,1,true,true,Policy::Live},
  {"warning_beeps",0,1,true,true,Policy::Live},
  {"reconnect_on_wake",0,1,true,true,Policy::Live},
  {"scan_seconds",15,60,false,true,Policy::Live},
  {"retry_limit",0,10,false,true,Policy::Live},
  {"brightness_pct",10,100,false,true,Policy::Live},
  {"mode",0,4,false,true,Policy::Live},
  {"gain_ceiling_db",0,60,false,true,Policy::Live},
  {"idle_minutes",1,10,false,true,Policy::Live},
  {"gain_db.0",0,60,false,true,Policy::Live},
  {"gain_db.1",0,60,false,true,Policy::Live},
  {"gain_db.2",0,60,false,true,Policy::Live},
  {"gain_db.3",0,60,false,true,Policy::Live},
  {"gain_db.4",0,60,false,true,Policy::Live},
  {"high_pass_hz.0",10,150,false,true,Policy::Live},
  {"high_pass_hz.1",10,150,false,true,Policy::Live},
  {"high_pass_hz.2",10,150,false,true,Policy::Live},
  {"high_pass_hz.3",10,150,false,true,Policy::Live},
  {"high_pass_hz.4",10,150,false,true,Policy::Live},
  {"low_pass_hz.0",200,8000,false,true,Policy::Live},
  {"low_pass_hz.1",200,8000,false,true,Policy::Live},
  {"low_pass_hz.2",200,8000,false,true,Policy::Live},
  {"low_pass_hz.3",200,8000,false,true,Policy::Live},
  {"low_pass_hz.4",200,8000,false,true,Policy::Live},
  {"mute",0,1,true,false,Policy::Live},
  {"audio_test_loop",0,1,true,false,Policy::ActionOnly},
  {"volume_pct",0,100,false,true,Policy::Live},
  {"notification_volume_pct",0,50,false,true,Policy::Live},
  {"volume_method",0,2,false,true,Policy::Live},
  {"software_volume_curve",0,1,false,true,Policy::Live},
  {"volume_popup",0,1,true,true,Policy::Live},
  {"visual_resolution",0,2,false,true,Policy::Live},
};
constexpr size_t count=sizeof(schema)/sizeof(schema[0]);
struct Snapshot { int value[count]{}; };
inline Snapshot capture(const Settings& s,bool muted,bool test){Snapshot x;
  x.value[0]=s.bt;
  x.value[1]=s.mic;
  x.value[2]=s.reconnect;
  x.value[3]=s.scanBoot;
  x.value[4]=s.allDevices;
  x.value[5]=s.chime;
  x.value[6]=s.reconnectChime;
  x.value[7]=s.demo;
  x.value[8]=s.wide;
  x.value[9]=s.reverse;
  x.value[10]=s.inverted;
  x.value[11]=s.autoOff;
  x.value[12]=s.powerBeeps;
  x.value[13]=s.wakeReconnect;
  x.value[14]=s.scanSec;
  x.value[15]=s.retries;
  x.value[16]=s.brightness;
  x.value[17]=s.mode;
  x.value[18]=s.ceiling;
  x.value[19]=s.idleMinutes;
  x.value[20]=s.gain[0];
  x.value[21]=s.gain[1];
  x.value[22]=s.gain[2];
  x.value[23]=s.gain[3];
  x.value[24]=s.gain[4];
  x.value[25]=s.low[0];
  x.value[26]=s.low[1];
  x.value[27]=s.low[2];
  x.value[28]=s.low[3];
  x.value[29]=s.low[4];
  x.value[30]=s.high[0];
  x.value[31]=s.high[1];
  x.value[32]=s.high[2];
  x.value[33]=s.high[3];
  x.value[34]=s.high[4];
  x.value[35]=muted;
  x.value[36]=test;
  x.value[37]=s.volume;
  x.value[38]=s.notification;
  x.value[39]=s.volumeMethod; x.value[40]=s.volumeCurve; x.value[41]=s.volumePopup; x.value[42]=s.visualResolution;
  return x;
}
inline bool equal(const Snapshot& a,const Snapshot& b){for(size_t i=0;i<count;++i)if(a.value[i]!=b.value[i])return false;return true;}
inline int find(const char* key){if(!key)return -1;for(size_t i=0;i<count;++i)if(!std::strcmp(key,schema[i].key))return int(i);return -1;}
inline void materialize(const Snapshot& x,Settings& s,bool& muted){
  s.bt=x.value[0];
  s.mic=x.value[1];
  s.reconnect=x.value[2];
  s.scanBoot=x.value[3];
  s.allDevices=x.value[4];
  s.chime=x.value[5];
  s.reconnectChime=x.value[6];
  s.demo=x.value[7];
  s.wide=x.value[8];
  s.reverse=x.value[9];
  s.inverted=x.value[10];
  s.autoOff=x.value[11];
  s.powerBeeps=x.value[12];
  s.wakeReconnect=x.value[13];
  s.scanSec=x.value[14];
  s.retries=x.value[15];
  s.brightness=x.value[16];
  s.mode=x.value[17];
  s.ceiling=x.value[18];
  s.idleMinutes=x.value[19];
  s.gain[0]=x.value[20];
  s.gain[1]=x.value[21];
  s.gain[2]=x.value[22];
  s.gain[3]=x.value[23];
  s.gain[4]=x.value[24];
  s.low[0]=x.value[25];
  s.low[1]=x.value[26];
  s.low[2]=x.value[27];
  s.low[3]=x.value[28];
  s.low[4]=x.value[29];
  s.high[0]=x.value[30];
  s.high[1]=x.value[31];
  s.high[2]=x.value[32];
  s.high[3]=x.value[33];
  s.high[4]=x.value[34];
  muted=x.value[35];
  s.volume=x.value[37];
  s.notification=x.value[38];
  s.volumeMethod=x.value[39]; s.volumeCurve=x.value[40]; s.volumePopup=x.value[41]; s.visualResolution=x.value[42];
}
struct Edit {const char* key; int value;};
struct Backend {
  Snapshot state{}; uint32_t rev=0; bool initialized=false;
  // Main task only. Observe before every request and after every local/BT mutation.
  bool observe(const Snapshot& x){if(initialized&&equal(state,x))return false;state=x;initialized=true;++rev;return true;}
  Result propose(uint32_t expected,const Edit* edits,size_t n,Snapshot& out,bool busy=false) const {
    if(!initialized||expected!=rev)return Result::Stale;
    if(busy)return Result::Busy;
    if(!edits||!n||n>count)return Result::Invalid;
    Snapshot candidate=state; bool seen[count]={};
    for(size_t i=0;i<n;++i){int k=find(edits[i].key);if(k<0)return Result::Unknown;
      if(seen[k])return Result::Duplicate;
      seen[k]=true;const auto& d=schema[k];int v=edits[i].value;
      if(v<d.min||v>d.max)return Result::Invalid;
      if(d.policy==Policy::ConfirmReboot)return Result::ConfirmRequired;
      if(d.policy==Policy::ActionOnly)return Result::UseAction;
      candidate.value[k]=v;
    }
    // Preserve local ceiling-reduction semantics: clamp untouched gains, reject explicit invalid gains.
    int ceiling=candidate.value[find("gain_ceiling_db")];
    for(size_t i=0;i<count;++i)if(!std::strncmp(schema[i].key,"gain_db.",8)){
      if(candidate.value[i]>ceiling){if(seen[i])return Result::Invalid;candidate.value[i]=ceiling;}
    }
    // All v0.1.4 HP ranges are below every allowed LP value.
    out=candidate;return Result::Ok;
  }
};
} // namespace sscontrol
