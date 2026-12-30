#include "companion_pair_gate.h"
#include <cassert>
#include <cstdio>
int main(){using namespace ssapi;uint8_t p[6],other[6]={1},zero[6]={};uint32_t code;
 assert(parsePeer("A1:b2:03:04:05:06",p));assert(p[0]==0xa1&&p[1]==0xb2);assert(!parsePeer("A1-b2:03:04:05:06",p));assert(!parsePeer("A1:b2:03:04:05:06x",p));assert(parsePeer("A1:b2:03:04:05:06",p));
 assert(parseCode("000123",code)&&code==123);assert(!parseCode("123",code));assert(!parseCode("12345x",code));
 PairGate g;assert(!g.arm(zero,0));assert(g.arm(p,10));assert(!g.arm(other,11));assert(!g.auth(p,true,12));assert(!g.admit(p,true,13));assert(!g.prompt(other,123,15));assert(g.prompt(p,123,20));assert(!g.prompt(p,456,21));assert(!g.confirm(456,22));assert(g.confirm(123,23));assert(!g.auth(other,true,24));assert(!g.auth(p,false,24));assert(g.auth(p,true,25));assert(!g.admit(p,false,26));assert(g.admit(p,true,27));assert(!g.admit(p,true,28));assert(g.live(100000));g.revoke();assert(!g.live(100001));assert(!g.arm(p,100002));
 PairGate timeout;assert(timeout.arm(p,0xfffffff0u));assert(timeout.prompt(p,123,0xfffffff5u));assert(timeout.promptExpired(0xfffffff5u+25000u));assert(!timeout.confirm(123,0xfffffff5u+25000u));assert(!timeout.live(0xfffffff0u+60000u));
 puts("PASS: one-shot phone approval, fresh numeric comparison, peer match, secure-open gate, deadlines and strict USB syntax");}
