#pragma once
#include "settings_backend.h"
#include <cstring>

// Persist only changed values using the existing NVS keys and types.
// Cache successful writes individually; failed writes remain pending for retry.
class SettingsStore {
  Settings saved;
  template<class Store> static bool write(Store& store,const char* key,bool value){return store.putBool(key,value)==sizeof(uint8_t);}
  template<class Store> static bool write(Store& store,const char* key,int value){return store.putInt(key,value)==sizeof(int32_t);}
  template<class Store,class T> static bool update(Store& store,const char* key,T value,T& previous){
    if(value==previous)return true;
    if(!write(store,key,value))return false;
    previous=value;return true;
  }
  template<class Store,size_t N> static bool update(Store& store,const char* key,const int (&value)[N],int (&previous)[N]){
    if(!std::memcmp(value,previous,sizeof previous))return true;
    if(store.putBytes(key,value,sizeof value)!=sizeof value)return false;
    std::memcpy(previous,value,sizeof previous);return true;
  }
public:
  void loaded(const Settings& settings){saved=settings;}
  template<class Store> bool save(Store& store,const Settings& s){
    bool ok=true;
    // Evaluate every write even if an earlier one fails.
    #define SS_SAVE(key,field) ok=update(store,key,s.field,saved.field)&&ok
    SS_SAVE("bt",bt);SS_SAVE("reconn",reconnect);SS_SAVE("scanboot",scanBoot);
    SS_SAVE("chime",chime);SS_SAVE("rechime",reconnectChime);SS_SAVE("all",allDevices);
    SS_SAVE("demo",demo);SS_SAVE("mic",mic);SS_SAVE("wide",wide);SS_SAVE("reverse",reverse);SS_SAVE("invert",inverted);
    SS_SAVE("scansec",scanSec);SS_SAVE("retryv2",retries);SS_SAVE("bright",brightness);SS_SAVE("mode",mode);SS_SAVE("ceiling",ceiling);
    SS_SAVE("volpct",volume);SS_SAVE("notifpct",notification);SS_SAVE("volpopup",volumePopup);SS_SAVE("visres",visualResolution);
    SS_SAVE("volmethod",volumeMethod);SS_SAVE("volcurve",volumeCurve);
    SS_SAVE("gain",gain);SS_SAVE("low",low);SS_SAVE("high",high);
    SS_SAVE("autooff",autoOff);SS_SAVE("pwbeep",powerBeeps);SS_SAVE("wakereconn",wakeReconnect);SS_SAVE("idlemin",idleMinutes);
    #undef SS_SAVE
    return ok;
  }
};
