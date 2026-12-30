#include "companion_session.h"
#include <cassert>
#include <string>
#include <vector>
#include <cstdio>
int main(){using namespace ssapi;using namespace sscontrol;
 Session s;Backend b;Settings settings;bool mute=false;b.observe(capture(settings,mute,false));
 const char* token="0123456789abcdef0123456789abcdef";
 unsigned calls=0;auto apply=[&](uint32_t rev,const Edit* edits,size_t n){++calls;Snapshot out;auto rc=b.propose(rev,edits,n,out,false);if(rc==Result::Ok){materialize(out,settings,mute);b.observe(capture(settings,mute,false));}return rc;};
 std::vector<uint8_t> sent;unsigned writes=0;auto write=[&](const uint8_t* p,size_t n){sent.assign(p,p+n);++writes;return true;};
 auto pump=[&](uint32_t t,bool auth=true){s.pump(t,auth,token,b,apply,write);};
 auto frame=[](uint8_t type,uint32_t seq,const std::string& msg){std::vector<uint8_t> v(ss::HEADER+msg.size());assert(ss::encode(v.data(),v.size(),type,seq,reinterpret_cast<const uint8_t*>(msg.data()),msg.size()));return v;};
 auto ack=[&](){s.written(s.generation,true,sent.size(),false);};
 auto text=[&](){return std::string(sent.begin()+ss::HEADER,sent.end());};
 assert(!s.open(1,false,true)&&!s.open(1,true,false));assert(s.open(1,true,true));
 auto hello=frame(ss::Control,7,"{\"op\":\"hello\",\"protocol\":1}");auto get=frame(ss::Control,8,"{\"op\":\"get_state\"}");
 assert(!s.receive(99,hello.data(),hello.size()));assert(s.receive(1,hello.data(),3));pump(0);assert(!writes);
 assert(s.receive(1,hello.data()+3,hello.size()-3));assert(s.receive(1,get.data(),get.size()));pump(1);assert(writes==1&&sent[3]==ss::Reply&&sent[4]==7);
 pump(2);assert(writes==1);s.written(99,true,sent.size(),false);pump(3);assert(writes==1);
 s.written(1,true,sent.size(),true);pump(4);assert(writes==1);s.congestion(1,false);pump(5);assert(writes==2&&sent[4]==8);ack();pump(6);assert(sent[3]==ss::State&&sent[4]==0);ack();
 settings.volume=35;b.observe(capture(settings,mute,false));settings.volume=40;b.observe(capture(settings,mute,false));pump(7);assert(sent[3]==ss::State&&text().find("\"volume_pct\":40")!=std::string::npos);ack();unsigned before=writes;pump(8);assert(writes==before);
 auto set=frame(ss::Control,9,std::string("{\"op\":\"set\",\"boot_session\":\"")+token+"\",\"if_rev\":"+std::to_string(b.rev)+",\"values\":{\"volume_pct\":45}}");assert(s.receive(1,set.data(),set.size()));pump(9);assert(calls==1&&settings.volume==45&&sent[4]==9);pump(5010);assert(!s.active&&s.inFlight);assert(!s.open(2,true,true));s.closed(1);assert(s.open(2,true,true));
 assert(s.receive(2,hello.data(),hello.size()));pump(0,false);assert(!s.active&&calls==1);s.closed(2);assert(s.open(3,true,true));
 auto bad=frame(ss::Audio,1,"x");assert(s.receive(3,bad.data(),bad.size()));pump(0);assert(!s.active);s.closed(3);assert(s.open(4,true,true));
 std::vector<uint8_t> flood(Session::RX_CAP+1);assert(!s.receive(4,flood.data(),flood.size())&&!s.active);assert(!s.open(5,true,true));s.closed(4);assert(s.open(5,true,true));
 assert(s.receive(5,hello.data(),hello.size()));pump(0);s.written(5,true,sent.size()-1,false);assert(!s.active);s.closed(5);assert(s.open(6,true,true));
 hello[0]='X';assert(s.receive(6,hello.data(),hello.size()));pump(0);assert(!s.active);
 printf("PASS: fragmented/coalesced frames, reply IDs, state coalescing, authorization, stale events, congestion, timeout, overflow, bad frame and short write; session %zu bytes\n",sizeof(Session));
}
