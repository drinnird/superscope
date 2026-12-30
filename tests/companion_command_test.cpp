#include "companion_command.h"
#include <cassert>
#include <cstdio>
using namespace ssapi;
static const char* read(const char* s,Command& c){return parse(reinterpret_cast<const uint8_t*>(s),strlen(s),c);}
int main(){Command c;
 assert(!read("{\"op\":\"set\",\"if_rev\":12,\"boot_session\":\"abc\",\"values\":{\"gain_db.1\":20,\"mute\":true}}",c));assert(c.n==2&&c.edits[1].value==1&&c.rev==12&&match(c,OP|REV|SESSION|VALUES));
 const char* bad[]={"{}","{\"op\":\"hello\",}","{\"op\":\"hello\"}x","{\"op\":\"hello\",\"op\":\"set\"}","{\"op\":\"set\",\"values\":{\"mute\":1}}","{\"op\":\"set\",\"values\":{\"volume_pct\":1.5}}","{\"op\":\"set\",\"values\":{\"volume_pct\":01}}","{\"op\":\"set\",\"values\":{\"volume_pct\":4294967296}}","{\"op\":\"set\",\"values\":{\"volume_pct\":-1}}","{\"op\":\"set\",\"values\":{\"mute\":true,\"mute\":false}}","{\"op\":\"set\",\"values\":{\"unknown\":0}}","{\"op\":\"set\",\"values\":{}}","{\"op\":\"hel\\u006co\"}","{\"op\":\"hello\",\"page\":true}"};
 for(auto s:bad)assert(read(s,c));
 assert(!read("{\"op\":\"get_schema\",\"page\":0}",c)&&match(c,OP|PAGE));
 assert(!read("{\"op\":\"hello\",\"protocol\":1,\"page\":0}",c)&&!match(c,OP|PROTOCOL));
 assert(!read("{\"op\":\"set\",\"if_rev\":4294967295}",c)&&c.rev==UINT32_MAX);
 puts("PASS: strict bounded control JSON, types, duplicates, overflow and command fields");}
