#include "companion_endpoint.h"
#include <cassert>
#include <cstdio>
#include <string>
int main(){using namespace ssapi;using namespace sscontrol;
  Endpoint e;Backend b;Settings s;bool mute=false; b.observe(capture(s,mute,false));Response r;
  const char* token="0123456789abcdef0123456789abcdef";bool busy=false;unsigned calls=0;
  auto apply=[&](uint32_t rev,const Edit* edits,size_t n){++calls;Snapshot out;auto rc=b.propose(rev,edits,n,out,busy);if(rc==Result::Ok){materialize(out,s,mute);b.observe(capture(s,mute,false));}return rc;};
  auto send=[&](bool auth,const std::string& msg){e.dispatch(auth,token,b,(const uint8_t*)msg.data(),msg.size(),apply,r);assert(r.size<=ss::MAX_PAYLOAD&&r.valid);return std::string(r.data,r.size);};
  assert(send(false,"{\"op\":\"hello\",\"protocol\":1}").find("UNAUTHORIZED")!=std::string::npos);
  assert(send(true,"{\"op\":\"get_state\"}").find("HELLO_REQUIRED")!=std::string::npos);
  assert(send(true,"{\"op\":\"hello\",\"protocol\":2}").find("UNSUPPORTED_PROTOCOL")!=std::string::npos);
  auto hello=send(true,"{\"op\":\"hello\",\"protocol\":1}");assert(hello.find(token)!=std::string::npos&&hello.find("\"schema_version\":4")!=std::string::npos);
  std::string all;for(unsigned i=0;i<pages;i++)all+=send(true,"{\"op\":\"get_schema\",\"page\":"+std::to_string(i)+"}");
  auto st=send(true,"{\"op\":\"get_state\"}");for(const auto& d:schema){assert(all.find(std::string("\"")+d.key+"\"")!=std::string::npos);assert(st.find(std::string("\"")+d.key+"\"")!=std::string::npos);}
  auto set=[&](uint32_t rev,const char* t,const std::string& vals){return send(true,"{\"op\":\"set\",\"boot_session\":\""+std::string(t)+"\",\"if_rev\":"+std::to_string(rev)+",\"values\":"+vals+"}");};
  auto rev=b.rev;assert(set(rev,"old","{\"volume_pct\":45}").find("STALE_SESSION")!=std::string::npos&&calls==0);
  assert(set(rev,token,"{\"volume_pct\":45,\"idle_minutes\":7}").find("\"volume_pct\":45")!=std::string::npos&&s.volume==45&&s.idleMinutes==7&&b.rev==rev+1);
  assert(set(rev,token,"{\"volume_pct\":50}").find("STALE_REV")!=std::string::npos&&s.volume==45);
  rev=b.rev;assert(set(rev,token,"{\"volume_pct\":45}").find("error")==std::string::npos&&b.rev==rev);
  assert(set(rev,token,"{\"volume_pct\":60,\"idle_minutes\":0}").find("INVALID_VALUE")!=std::string::npos&&s.volume==45&&b.rev==rev);
  assert(set(rev,token,"{\"microphone_enabled\":true}").find("CONFIRM_REQUIRED")!=std::string::npos);
  assert(set(rev,token,"{\"audio_test_loop\":true}").find("USE_ACTION")!=std::string::npos);
  busy=true;assert(set(rev,token,"{\"volume_pct\":50}").find("BUSY")!=std::string::npos&&s.volume==45);
  assert(send(true,"{\"op\":\"action\",\"name\":\"power_off\"}").find("UNSUPPORTED")!=std::string::npos);
  assert(send(false,"{\"op\":\"get_state\"}").find("UNAUTHORIZED")!=std::string::npos);
  assert(send(true,"{\"op\":\"get_state\"}").find("HELLO_REQUIRED")!=std::string::npos);
  // Worst-case descriptor values must still fit in a single state frame.
  for(size_t i=0;i<count;i++){b.state.value[i]=schema[i].max;}r=Response{};Endpoint::state(r,b,token);assert(r.valid&&r.size<ss::MAX_PAYLOAD);
  printf("PASS: authorization gate, hello, %zu settings, %u schema pages, stale writes, atomicity, confirmation policies, busy and frame limits (max state %zu bytes)\n",count,pages,r.size);
}
