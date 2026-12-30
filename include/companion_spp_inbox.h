#pragma once
// SDK callback boundary. Registered only by the explicit SPP lab build.
#include <esp_spp_api.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <atomic>
#include <cstring>
namespace ssapi {
struct SppEvent {
  esp_spp_cb_event_t kind=ESP_SPP_INIT_EVT;
  uint32_t handle=0; int status=0; uint16_t length=0; bool congested=false;
  uint8_t peer[6]{}, data[ESP_SPP_MAX_MTU]{};
};
class SppInbox {
  QueueHandle_t queue=nullptr;
  std::atomic<bool> lost{false};
public:
  // Allocate once before registering any callback; never delete while SDK live.
  bool allocate(){if(!queue)queue=xQueueCreate(8,sizeof(SppEvent));return queue!=nullptr;}
  bool failed()const{return lost.load();}
  bool pop(SppEvent& e){return queue&&xQueueReceive(queue,&e,0)==pdTRUE;}
  // Called from SPP callback task; copy transient data, never apply settings.
  void capture(esp_spp_cb_event_t kind,const esp_spp_cb_param_t* p){
    if(!queue||!p){lost=true;return;}
    SppEvent e;e.kind=kind;
    switch(kind){
      case ESP_SPP_INIT_EVT:e.status=p->init.status;break;
      case ESP_SPP_UNINIT_EVT:e.status=p->uninit.status;break;
      case ESP_SPP_START_EVT:e.status=p->start.status;e.handle=p->start.handle;break;
      case ESP_SPP_SRV_STOP_EVT:e.status=p->srv_stop.status;break;
      case ESP_SPP_SRV_OPEN_EVT:e.status=p->srv_open.status;e.handle=p->srv_open.handle;std::memcpy(e.peer,p->srv_open.rem_bda,6);break;
      case ESP_SPP_CLOSE_EVT:e.status=p->close.status;e.handle=p->close.handle;break;
      case ESP_SPP_WRITE_EVT:e.status=p->write.status;e.handle=p->write.handle;e.congested=p->write.cong;
        if(p->write.len<0||p->write.len>65535){lost=true;return;}e.length=uint16_t(p->write.len);break;
      case ESP_SPP_CONG_EVT:e.status=p->cong.status;e.handle=p->cong.handle;e.congested=p->cong.cong;break;
      case ESP_SPP_DATA_IND_EVT:e.status=p->data_ind.status;e.handle=p->data_ind.handle;e.length=p->data_ind.len;
        if(e.length>sizeof(e.data)||(e.length&&!p->data_ind.data)){lost=true;return;}
        if(e.length)std::memcpy(e.data,p->data_ind.data,e.length);
        break;
      default:return;
    }
    if(xQueueSend(queue,&e,0)!=pdTRUE)lost=true;
  }
};

}
