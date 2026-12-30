#pragma once
#include "companion_command.h"
#include "companion_frame.h"
#include <cstdio>
#include <cstdarg>
namespace ssapi {
// Transport-independent main-task endpoint. Authentication is supplied by the
// transport; a boot token protects against stale writes, not unauthorized access.
struct Response {
  char data[ss::MAX_PAYLOAD+1]{};
  size_t size=0; uint8_t type=ss::Reply; bool valid=true;
  bool append(const char* fmt,...){
    if(!valid)return false;
    va_list ap;va_start(ap,fmt);int n=vsnprintf(data+size,sizeof(data)-size,fmt,ap);va_end(ap);
    if(n<0||size_t(n)>=sizeof(data)-size){valid=false;return false;}size+=size_t(n);return true;
  }
  void error(const char* code){size=0;valid=true;type=ss::Error;append("{\"error\":\"%s\"}",code);}
  void finish(){if(!valid)error("RESPONSE_TOO_LARGE");}
};
constexpr unsigned pageSize=6;
constexpr unsigned pages=(sscontrol::count+pageSize-1)/pageSize;
inline const char* policy(sscontrol::Policy p){return p==sscontrol::Policy::Live?"live":p==sscontrol::Policy::ConfirmReboot?"local_confirmation_reboot":"action_only";}
inline bool validToken(const char* s){if(!s||strlen(s)!=32)return false;for(unsigned i=0;i<32;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;return true;}
struct Endpoint {
  bool greeted=false;
  void reset(){greeted=false;}
  static void state(Response& r,const sscontrol::Backend& b,const char* token){
    r.append("{\"boot_session\":\"%s\",\"rev\":%lu,\"values\":{",token,(unsigned long)b.rev);
    for(size_t i=0;i<sscontrol::count;i++){
      const auto& d=sscontrol::schema[i];r.append("%s\"%s\":",i?",":"",d.key);
      if(d.boolean)r.append("%s",b.state.value[i]?"true":"false");else r.append("%d",b.state.value[i]);
    }r.append("}}");
  }
  // Caller must refresh b from live settings before dispatch and after apply.
  // One instance per approved connection. Do not call from a Bluetooth callback.
  template<class Apply> void dispatch(bool authorized,const char* token,sscontrol::Backend& b,const uint8_t* data,size_t n,Apply apply,Response& r){
    r=Response{};
    if(!authorized){reset();r.error("UNAUTHORIZED");return;}
    if(!validToken(token)||!b.initialized){r.error("BUSY");return;}
    Command c;const char* err=parse(data,n,c);if(err){r.error(err);return;}
    if(!strcmp(c.op,"hello")){
      if(!match(c,OP|PROTOCOL)){r.error("INVALID_REQUEST");return;}
      if(c.protocol!=1){reset();r.error("UNSUPPORTED_PROTOCOL");return;}
      greeted=true;r.append("{\"protocol\":1,\"schema_version\":4,\"boot_session\":\"%s\",\"schema_pages\":%u,\"capabilities\":[\"get_schema\",\"get_state\",\"set\"],\"recording\":false}",token,pages);
    }else if(!greeted){r.error("HELLO_REQUIRED");return;}
    else if(!strcmp(c.op,"get_state")){
      if(!match(c,OP)){r.error("INVALID_REQUEST");return;}state(r,b,token);
    }else if(!strcmp(c.op,"get_schema")){
      if(!match(c,OP|PAGE)||c.page>=pages){r.error("INVALID_REQUEST");return;}
      r.append("{\"page\":%lu,\"pages\":%u,\"schema_version\":4,\"settings\":[",(unsigned long)c.page,pages);
      size_t first=c.page*pageSize;
      for(size_t i=first;i<sscontrol::count&&i<first+pageSize;i++){
        const auto& d=sscontrol::schema[i];r.append("%s{\"key\":\"%s\",\"kind\":\"%s\",\"min\":%d,\"max\":%d,\"persistent\":%s,\"policy\":\"%s\"}",i==first?"":",",d.key,d.boolean?"boolean":"integer",d.min,d.max,d.persistent?"true":"false",policy(d.policy));
      }r.append("]}");
    }else if(!strcmp(c.op,"set")){
      if(!match(c,OP|REV|SESSION|VALUES)){r.error("INVALID_REQUEST");return;}
      if(strcmp(c.session,token)){r.error("STALE_SESSION");return;}
      const char* e=result(apply(c.rev,c.edits,c.n));if(e){r.error(e);return;}state(r,b,token);
    }else {r.error("UNSUPPORTED");return;}
    r.finish();
  }
};
} // namespace ssapi
