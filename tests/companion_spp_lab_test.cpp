#include "companion_spp_lab.h"
#include <cassert>
#include <cstdio>
int main(){using namespace ssapi;using namespace sscontrol;
 Settings s;Backend b;b.observe(capture(s,false,false));auto apply=[](uint32_t,const Edit*,size_t){return Result::Ok;};
 const char* token="0123456789abcdef0123456789abcdef";uint8_t p[6]={1,2,3,4,5,6};
 auto pump=[&](SppLab& lab,uint32_t now,bool safe=true){fakeNow=now;lab.pump(now,safe,token,b,apply);};
 auto start=[&](SppLab& lab){assert(lab.arm(p,0));assert(lab.interceptPairing());esp_spp_cb_param_t e{};fakeCallback(ESP_SPP_INIT_EVT,&e);pump(lab,1);fakeCallback(ESP_SPP_START_EVT,&e);pump(lab,2);};
 auto open=[&](SppLab& lab){esp_spp_cb_param_t e{};e.srv_open.handle=7;memcpy(e.srv_open.rem_bda,p,6);fakeCallback(ESP_SPP_SRV_OPEN_EVT,&e);pump(lab,5);};
 SppLab unauthorized;start(unauthorized);open(unauthorized);assert(fakeDisconnect==1&&fakeDeinit==1&&fakeWrites==0);
 esp_spp_cb_param_t e{};fakeCallback(ESP_SPP_UNINIT_EVT,&e);pump(unauthorized,6);assert(unauthorized.shutdownReady());assert(!unauthorized.arm(p,7));
 SppLab approved;start(approved);assert(fakeSecurity==(ESP_SPP_SEC_AUTHENTICATE|ESP_SPP_SEC_ENCRYPT|ESP_SPP_SEC_MITM));
 approved.numeric(p,123,3);approved.confirm(123,4);approved.auth(p,true,4);open(approved);assert(fakeConfirm==1&&fakeDeinit==1);
 uint8_t wire[128];const char* hello="{\"op\":\"hello\",\"protocol\":1}";size_t n=ss::encode(wire,sizeof wire,ss::Control,1,reinterpret_cast<const uint8_t*>(hello),strlen(hello));
 e.data_ind.handle=7;e.data_ind.len=uint16_t(n);e.data_ind.data=wire;fakeCallback(ESP_SPP_DATA_IND_EVT,&e);memset(wire,0,n);pump(approved,6);assert(fakeWrites==1&&fakeTx[3]==ss::Reply);
 // Revocation while write outstanding: no more dispatcher activity; no reuse.
 pump(approved,7,false);assert(fakeDeinit==2);pump(approved,5007,false);assert(approved.shutdownReady());assert(!approved.arm(p,5008));
 SppLab overflow;start(overflow);for(int i=0;i<9;i++)fakeCallback(ESP_SPP_CONG_EVT,&e);pump(overflow,4);assert(fakeDeinit==3&&fakeWrites==1);
 puts("PASS: mock native SPP adapter lifecycle, denied open, approved framed request, transient data copy, power revocation and callback queue overflow (not target SDK)");
}
