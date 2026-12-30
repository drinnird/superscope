#include "companion_link.h"
#include <cassert>
#include <cstdio>
int main(){using namespace ssapi;using namespace sscontrol;
 Link l;Backend b;Settings s;b.observe(capture(s,false,false));unsigned dis=0,writes=0;
 auto apply=[](uint32_t,const Edit*,size_t){return Result::Ok;};
 auto write=[&](uint32_t,const uint8_t*,size_t){++writes;return true;};
 auto close=[&](uint32_t h){assert(h==7);++dis;return true;};
 auto pump=[&](uint32_t t,bool auth=true){l.pump(t,auth,"0123456789abcdef0123456789abcdef",b,apply,write,close);};
 assert(!l.open(7,true,false));assert(!l.open(7,false,true));assert(l.open(7,true,true));auto g=l.generation;
 assert(!l.open(8,true,true));uint8_t x='S';assert(!l.receive(7,g+1,&x,1));assert(l.receive(7,g,&x,1));pump(10);pump(5010);assert(l.closing&&dis==1);pump(10010);assert(l.poisoned);l.closed(7,g);assert(!l.open(7,true,true));
 Link m;assert(m.open(7,true,true));g=m.generation;m.close(1,"revoke",close);assert(!m.open(7,true,true));m.closed(7,g+1);assert(m.closing);m.closed(7,g);assert(m.open(7,true,true));assert(m.generation!=g);assert(!m.receive(7,g,&x,1));m.congestion(7,m.generation,true);m.pump(0,true,"0123456789abcdef0123456789abcdef",b,apply,write,close);m.pump(5000,true,"0123456789abcdef0123456789abcdef",b,apply,write,close);assert(m.closing);assert(writes==0);
 puts("PASS: approved encrypted link ownership, stale generations, partial frame and congestion deadlines, close quarantine");
}
