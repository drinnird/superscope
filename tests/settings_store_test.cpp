#include "settings_store.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
struct FakeStore {
  std::vector<std::string> keys;
  std::string fail;
  size_t write(const char* key,size_t n){keys.emplace_back(key);return fail==key?0:n;}
  size_t putBool(const char* key,bool){return write(key,1);}
  size_t putInt(const char* key,int){return write(key,4);}
  size_t putBytes(const char* key,const void*,size_t n){return write(key,n);}
};
int main(){
  Settings s;SettingsStore store;FakeStore nv;store.loaded(s);
  assert(store.save(nv,s)&&nv.keys.empty());
  s.volume=35;assert(store.save(nv,s)&&nv.keys==std::vector<std::string>{"volpct"});
  nv.keys.clear();assert(store.save(nv,s)&&nv.keys.empty());
  s.volumePopup=false;s.gain[2]=12;s.mic=true;nv.fail="gain";
  assert(!store.save(nv,s));assert((nv.keys==std::vector<std::string>{"mic","volpopup","gain"}));
  nv.keys.clear();nv.fail.clear();assert(store.save(nv,s)&&nv.keys==std::vector<std::string>{"gain"});
  nv.keys.clear();assert(store.save(nv,s)&&nv.keys.empty());
  s.low[1]=100;s.high[3]=2000;s.bt=false;assert(store.save(nv,s));
  assert((nv.keys==std::vector<std::string>{"bt","low","high"}));
  nv.keys.clear();s.visualResolution=2;assert(store.save(nv,s)&&nv.keys==std::vector<std::string>{"visres"});
  puts("PASS: unchanged settings skipped, one-key volume save, original key/type mapping, failed-write retry and array edits");
}
