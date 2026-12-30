#pragma once
#include "companion_endpoint.h"
namespace ssapi {
// USB-only development transport. No network authentication claims. Explicitly
// compiled into lab build only. Bounded input; overlong lines discarded entirely.
struct UsbLab {
 Endpoint endpoint; char line[ss::MAX_PAYLOAD+4]{}; size_t used=0; bool overflow=false, enabled=false;
 void disable(){enabled=false;endpoint.reset();used=0;overflow=false;}
 template<class Apply,class Emit,class Extra> void byte(uint8_t c,bool safe,const char* token,sscontrol::Backend& b,Apply apply,Emit emit,Extra extra){
   if(!safe){disable();return;}
   if(c=='\r')return;
   if(c!='\n'){if(used<sizeof(line)-1&&!overflow)line[used++]=char(c);else overflow=true;return;}
   line[used]=0;
   if(!overflow&&strlen(line)==used){
     if(extra(line)){}
     else if(!strcmp(line,"SS ENABLE")){enabled=true;endpoint.reset();emit("{\"lab\":true,\"enabled\":true}");}
     else if(!strcmp(line,"SS DISABLE")){enabled=false;endpoint.reset();emit("{\"lab\":true,\"enabled\":false}");}
     else if(enabled&&used>3&&!memcmp(line,"SS ",3)){
       Response r;endpoint.dispatch(true,token,b,reinterpret_cast<const uint8_t*>(line+3),used-3,apply,r);emit(r.data);
     }
   }else if(enabled)emit("{\"error\":\"INVALID_LINE\"}");
   used=0;overflow=false;
 }
 template<class Apply,class Emit> void byte(uint8_t c,bool safe,const char* token,sscontrol::Backend& b,Apply apply,Emit emit){byte(c,safe,token,b,apply,emit,[](const char*){return false;});}
};
}
