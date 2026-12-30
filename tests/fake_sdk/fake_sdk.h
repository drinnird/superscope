#pragma once
// Minimal host simulation of the documented SDK event surface. Not an SDK or
// ABI substitute; tests policy/lifecycle and copied payloads only.
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>
using esp_err_t=int;
constexpr int ESP_OK=0;
inline const char* esp_err_to_name(int x){return x==0?"ESP_OK":"FAIL";}
inline uint32_t fakeNow=0;
inline uint32_t millis(){return fakeNow;}
struct FakeSerial {template<class... T> void printf(const char*,T...){} void println(const char*){}};
inline FakeSerial Serial;
struct FakeESP {unsigned getFreeHeap(){return 50000;}};
inline FakeESP ESP;
using portMUX_TYPE=int;
#define portMUX_INITIALIZER_UNLOCKED 0
inline void portENTER_CRITICAL(portMUX_TYPE*){} inline void portEXIT_CRITICAL(portMUX_TYPE*){}
struct FakeQueue {size_t cap,size;std::deque<std::vector<uint8_t>> q;};
using QueueHandle_t=FakeQueue*;
constexpr int pdTRUE=1;
inline std::deque<FakeQueue> queues;
inline QueueHandle_t xQueueCreate(size_t n,size_t s){queues.push_back({n,s,{}});return &queues.back();}
inline int xQueueSend(QueueHandle_t q,const void* p,int){if(q->q.size()>=q->cap)return 0;auto b=static_cast<const uint8_t*>(p);q->q.emplace_back(b,b+q->size);return pdTRUE;}
inline int xQueueReceive(QueueHandle_t q,void* p,int){if(q->q.empty())return 0;memcpy(p,q->q.front().data(),q->size);q->q.pop_front();return pdTRUE;}
constexpr size_t ESP_SPP_MAX_MTU=990;
using esp_spp_sec_t=uint16_t;
constexpr int ESP_SPP_SEC_AUTHENTICATE=1,ESP_SPP_SEC_ENCRYPT=2,ESP_SPP_SEC_MITM=4;
constexpr int ESP_SPP_ROLE_SLAVE=0,ESP_SPP_MODE_CB=0,ESP_SPP_SUCCESS=0;
enum esp_spp_cb_event_t{ESP_SPP_INIT_EVT,ESP_SPP_UNINIT_EVT,ESP_SPP_START_EVT,ESP_SPP_SRV_STOP_EVT,ESP_SPP_SRV_OPEN_EVT,ESP_SPP_CLOSE_EVT,ESP_SPP_WRITE_EVT,ESP_SPP_CONG_EVT,ESP_SPP_DATA_IND_EVT};
struct esp_spp_cb_param_t{
 struct Basic{int status=0;};struct Handle{int status=0;uint32_t handle=0;};
 Basic init,uninit,srv_stop;Handle start,close;
 struct Open{int status=0;uint32_t handle=0;uint8_t rem_bda[6]{};}srv_open;
 struct Write{int status=0;uint32_t handle=0;int len=0;bool cong=false;}write;
 struct Cong{int status=0;uint32_t handle=0;bool cong=false;}cong;
 struct Data{int status=0;uint32_t handle=0;uint16_t len=0;uint8_t* data=nullptr;}data_ind;
};
using esp_spp_cb_t=void(*)(esp_spp_cb_event_t,esp_spp_cb_param_t*);
inline esp_spp_cb_t fakeCallback=nullptr;
inline int fakeInit=0,fakeStart=0,fakeDeinit=0,fakeConfirm=0,fakeReject=0,fakeDisconnect=0,fakeWrites=0;
inline uint16_t fakeSecurity=0;
inline std::vector<uint8_t> fakeTx;
inline esp_err_t esp_spp_register_callback(esp_spp_cb_t f){fakeCallback=f;return 0;}
inline esp_err_t esp_spp_init(int){++fakeInit;return 0;}
inline esp_err_t esp_spp_start_srv(uint16_t sec,int,int,const char*){++fakeStart;fakeSecurity=sec;return 0;}
inline esp_err_t esp_spp_deinit(){++fakeDeinit;return 0;}
inline esp_err_t esp_spp_disconnect(uint32_t){++fakeDisconnect;return 0;}
inline esp_err_t esp_spp_write(uint32_t,int n,uint8_t* p){++fakeWrites;fakeTx.assign(p,p+n);return 0;}
using esp_bt_io_cap_t=uint8_t;
constexpr int ESP_BT_IO_CAP_NONE=0,ESP_BT_IO_CAP_IO=1,ESP_BT_SP_IOCAP_MODE=0,ESP_BT_CONNECTABLE=1,ESP_BT_NON_CONNECTABLE=0,ESP_BT_NON_DISCOVERABLE=0,ESP_BT_GENERAL_DISCOVERABLE=1;
inline esp_err_t esp_bt_gap_set_security_param(int,void*,size_t){return 0;}
inline esp_err_t esp_bt_gap_set_scan_mode(int,int){return 0;}
inline esp_err_t esp_bt_gap_ssp_confirm_reply(uint8_t*,bool yes){if(yes)++fakeConfirm;else ++fakeReject;return 0;}
