#pragma once
// Bench-only native IDF 4.4.7 server. USB is the local approval boundary.
// No recording, no persistent phone approval, no second session until reboot.
#include "companion_pair_gate.h"
#include "companion_spp_inbox.h"
#include "companion_link.h"
#include <esp_gap_bt_api.h>
#include <esp_err.h>
#include <Arduino.h>
namespace ssapi {
class SppLab {
  enum Phase {Idle,Initializing,Starting,Listening,Serving,Stopping,Stopped,Quarantine};
  Phase phase=Idle;
  uint32_t phaseAt=0;
  bool initOK=false, deinitSent=false;
  PairGate gate;
  Link link;
  SppInbox inbox;
  SppEvent event; // static object avoids an extra MTU-size loop-stack allocation
  std::atomic<bool> ownsPairing{false};
  portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
  uint8_t candidate[6]{};
  // Successful open is evidence that the configured SDK service security
  // policy was satisfied, NOT an independently measured encryption state.
  static constexpr esp_spp_sec_t security=ESP_SPP_SEC_AUTHENTICATE|ESP_SPP_SEC_ENCRYPT|ESP_SPP_SEC_MITM;
  static SppLab*& instance(){static SppLab* value=nullptr;return value;}
  static void callback(esp_spp_cb_event_t e,esp_spp_cb_param_t* p){if(instance())instance()->inbox.capture(e,p);}
  static bool step(const char* what,esp_err_t rc){Serial.printf("[SPP-LAB %lu] %s: %s heap=%u\n",(unsigned long)millis(),what,esp_err_to_name(rc),(unsigned)ESP.getFreeHeap());return rc==ESP_OK;}
  void setPhase(Phase p,uint32_t now){phase=p;phaseAt=now;}
  void restoreIO(){
    esp_bt_io_cap_t cap=ESP_BT_IO_CAP_NONE;
    step("restore IO policy",esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&cap,sizeof cap));
    // While stopping, the selected phone is still never auto-confirmed by the
    // earbud policy because it is a distinct address. Restore normal policy.
    ownsPairing=false;
  }
  void requestDeinit(uint32_t now){
    if(deinitSent)return;
    deinitSent=true;
    if(!step("deinit",esp_spp_deinit())){setPhase(Quarantine,now);restoreIO();}
  }
  void stop(uint32_t now,const char* why){
    if(phase==Idle||phase==Stopped||phase==Quarantine||phase==Stopping)return;
    Serial.printf("[SPP-LAB %lu] revoke: %s\n",(unsigned long)now,why);
    if(gate.prompted)esp_bt_gap_ssp_confirm_reply(gate.peer,false);
    gate.revoke();link.session.stop(why);setPhase(Stopping,now);
    // Keep allocated buffers intact until SDK close/deinit. No second arm.
    step("close discovery",esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE));
    if(initOK)requestDeinit(now);
  }
  bool write(uint32_t h,const uint8_t* p,size_t n){return step("write submit",esp_spp_write(h,int(n),const_cast<uint8_t*>(p)));}
public:
  // Callback-side policy: intercept only while the lab owns pairing. Address
  // is copied before the atomic flag is set; it never changes until reboot.
  bool interceptPairing()const{return ownsPairing.load();}
  bool isCandidate(const uint8_t* p){portENTER_CRITICAL(&mux);bool match=memcmp(candidate,p,6)==0;portEXIT_CRITICAL(&mux);return match;}
  bool busy()const{return phase==Initializing||phase==Starting||phase==Listening||phase==Serving||phase==Stopping;}
  bool shutdownReady()const{return !busy();}
  // USB command after a stable earbud link, mic disabled, no patient data.
  bool arm(const uint8_t* peer,uint32_t now){
    if(phase!=Idle||!gate.arm(peer,now))return false;
    if(!inbox.allocate()){setPhase(Stopped,now);gate.revoke();return false;}
    portENTER_CRITICAL(&mux);memcpy(candidate,peer,6);portEXIT_CRITICAL(&mux);
    ownsPairing=true;instance()=this;
    esp_bt_io_cap_t cap=ESP_BT_IO_CAP_IO;
    if(!step("numeric comparison IO",esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&cap,sizeof cap))||
       !step("register callback",esp_spp_register_callback(callback))){gate.revoke();setPhase(Stopped,now);restoreIO();return false;}
    setPhase(Initializing,now);
    if(!step("init callback mode",esp_spp_init(ESP_SPP_MODE_CB))){gate.revoke();setPhase(Stopped,now);restoreIO();return false;}
    return true;
  }
  void numeric(const uint8_t* peer,uint32_t number,uint32_t now){
    if(phase==Listening&&gate.prompt(peer,number,now)){
      Serial.printf("[SPP-LAB] Compare code on phone: %06lu; USB SPP CONFIRM <six digits> within 25s\n",(unsigned long)number);
    }else{uint8_t copy[6];memcpy(copy,peer,6);esp_bt_gap_ssp_confirm_reply(copy,false);stop(now,"unexpected comparison");}
  }
  void confirm(uint32_t code,uint32_t now){
    if(phase!=Listening||!gate.confirm(code,now)){stop(now,"invalid or expired confirmation");return;}
    if(!step("local confirmation",esp_bt_gap_ssp_confirm_reply(gate.peer,true)))stop(now,"confirm submit failed");
  }
  void auth(const uint8_t* p,bool ok,uint32_t now){if(gate.armed&&gate.matches(p)&&!gate.auth(p,ok,now))stop(now,"authentication failed or not freshly confirmed");}
  void aclDown(const uint8_t* p,uint32_t now){if(gate.armed&&gate.matches(p))stop(now,"phone ACL disconnected");}
  void revoke(uint32_t now,const char* why){stop(now,why);}
  template<class Apply> void pump(uint32_t now,bool safe,const char* token,sscontrol::Backend& backend,Apply apply){
    if(!busy())return;
    if(!safe)stop(now,"local power/earbud policy");
    if(inbox.failed())stop(now,"callback queue overflow");
    if(gate.armed&&(!gate.live(now)||gate.promptExpired(now)))stop(now,"pairing window expired");
    if((phase==Initializing||phase==Starting)&&uint32_t(now-phaseAt)>=8000)stop(now,"profile timeout");
    for(unsigned i=0;i<8&&inbox.pop(event);++i){
      const auto& e=event;const bool ok=e.status==ESP_SPP_SUCCESS;
      switch(e.kind){
        case ESP_SPP_INIT_EVT:
          if(!ok){gate.revoke();setPhase(Stopped,now);restoreIO();break;}
          initOK=true;
          if(phase==Stopping){requestDeinit(now);break;}
          if(phase!=Initializing){stop(now,"unexpected INIT");break;}
          setPhase(Starting,now);
          if(!step("start authenticated encrypted MITM service",esp_spp_start_srv(security,ESP_SPP_ROLE_SLAVE,0,"Superscope Control Lab")))stop(now,"server submit failed");
          break;
        case ESP_SPP_START_EVT:
          if(phase==Stopping)break;
          if(!ok||phase!=Starting){stop(now,"server start failed");break;}
          setPhase(Listening,now);
          if(!step("limited pairing discovery",esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,ESP_BT_GENERAL_DISCOVERABLE)))stop(now,"scan mode failed");
          else Serial.println("[SPP-LAB] service ready; connect only the nominated phone");
          break;
        case ESP_SPP_SRV_OPEN_EVT:
          // No pre-confirmation buffering. Any unexpected/second open revokes
          // the entire one-shot service, so a reused handle cannot be admitted.
          if(phase!=Listening||!ok||!gate.admit(e.peer,true,now)||!link.open(e.handle,true,true)){
            if(ok&&e.handle&&phase!=Stopping)step("reject open",esp_spp_disconnect(e.handle));
            stop(now,"unapproved or second open");break;
          }
          setPhase(Serving,now);
          if(!step("hide pairing discovery",esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,ESP_BT_NON_DISCOVERABLE)))stop(now,"scan mode failed");
          else Serial.printf("[SPP-LAB] one-shot approved control link handle=%lu\n",(unsigned long)e.handle);
          break;
        case ESP_SPP_DATA_IND_EVT:
          if(phase==Serving&&ok&&link.matches(e.handle,link.generation)){
            if(!link.receive(e.handle,link.generation,e.data,e.length))stop(now,"RX overflow");
          }else if(phase!=Stopping)stop(now,"unexpected data");
          break;
        case ESP_SPP_WRITE_EVT:
          if(phase==Serving&&link.matches(e.handle,link.generation)){link.written(e.handle,link.generation,ok,e.length,e.congested);if(link.session.fault)stop(now,link.session.reason);}
          else if(phase!=Stopping)stop(now,"unexpected write event");
          break;
        case ESP_SPP_CONG_EVT:
          if(phase==Serving&&ok&&link.matches(e.handle,link.generation))link.congestion(e.handle,link.generation,e.congested);
          else if(phase!=Stopping)stop(now,"unexpected congestion event");
          break;
        case ESP_SPP_CLOSE_EVT:
          if(ok&&link.matches(e.handle,link.generation))link.closed(e.handle,link.generation);
          stop(now,"close event");break;
        case ESP_SPP_UNINIT_EVT:
          gate.revoke();setPhase(ok?Stopped:Quarantine,now);restoreIO();Serial.println("[SPP-LAB] closed; reboot before another trial");return;
        case ESP_SPP_SRV_STOP_EVT:stop(now,"server stopped");break;
        default:break;
      }
      if(!busy())return;
    }
    if(phase==Serving){
      link.pump(now,safe&&gate.live(now),token,backend,apply,
        [&](uint32_t h,const uint8_t* p,size_t n){return write(h,p,n);},
        [&](uint32_t h){return step("fault disconnect",esp_spp_disconnect(h));});
      if(link.closing||link.poisoned)stop(now,link.session.reason);
    }
    if(phase==Stopping&&uint32_t(now-phaseAt)>=5000){
      // Best effort teardown even if INIT callback was lost; never reuse SDK
      // buffers/handles, never grant access again in this boot.
      if(!deinitSent)step("timeout deinit",esp_spp_deinit());
      setPhase(Quarantine,now);restoreIO();Serial.println("[SPP-LAB] teardown unconfirmed; reboot required");
    }
  }
};
}
