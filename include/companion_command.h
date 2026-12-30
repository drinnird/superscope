#pragma once
#include "settings_backend.h"
#include <cstdint>
#include <cstring>
namespace ssapi {
// Deliberately bounded JSON subset: ASCII unescaped strings, exact integers,
// booleans, flat root object and one flat values object. No dynamic allocation.
struct Command {
  char op[24]{}, session[33]{}, name[40]{}, peer[18]{};
  uint32_t rev=0, protocol=0, page=0, mode=0; bool enabled=false;
  sscontrol::Edit edits[sscontrol::count]{}; size_t n=0;
  uint32_t fields=0;
};
enum Field : uint32_t { OP=1, SESSION=2, REV=4, VALUES=8, PROTOCOL=16, PAGE=32, NAME=64, ENABLED=128, PEER=256, MODE=512 };
struct Parser {
  const uint8_t* p; const uint8_t* end;
  void ws(){while(p<end&&(*p==' '||*p=='\t'||*p=='\n'||*p=='\r'))++p;}
  bool take(char c){ws();if(p==end||*p!=uint8_t(c))return false;++p;return true;}
  bool str(char* out,size_t cap){if(!take('"'))return false;size_t n=0;while(p<end&&*p!='"'){
      if(*p<32||*p>126||*p=='\\'||n+1>=cap)return false;
      out[n++]=char(*p++);
    }if(p==end)return false;++p;out[n]=0;return true;}
  bool number(uint32_t& out){ws();if(p==end||*p<'0'||*p>'9')return false;out=0;bool zero=*p=='0';
    do{unsigned d=*p++-'0';if(out>(UINT32_MAX-d)/10)return false;out=out*10+d;
      if(zero&&p<end&&*p>='0'&&*p<='9')return false;
    }while(p<end&&*p>='0'&&*p<='9');return true;}
  bool boolean(bool& out){ws();if(end-p>=4&&!memcmp(p,"true",4)){p+=4;out=true;return true;}if(end-p>=5&&!memcmp(p,"false",5)){p+=5;out=false;return true;}return false;}
  const char* values(Command& c){if(!take('{'))return "INVALID_JSON";bool seen[sscontrol::count]={};if(take('}'))return "INVALID_VALUE";
    do{char key[40];if(!str(key,sizeof key)||!take(':'))return "INVALID_JSON";
      int k=sscontrol::find(key);if(k<0)return "UNKNOWN_FIELD";if(seen[k])return "DUPLICATE_FIELD";seen[k]=true;
      uint32_t v=0;if(sscontrol::schema[k].boolean){bool b;if(!boolean(b))return "INVALID_VALUE";v=b;}
      else if(!number(v)||v>uint32_t(sscontrol::schema[k].max))return "INVALID_VALUE";
      c.edits[c.n++]={sscontrol::schema[k].key,int(v)};
      if(take('}'))return nullptr;
    }while(take(','));return "INVALID_JSON";
  }
};
inline const char* parse(const uint8_t* data,size_t n,Command& c){
  if(!data||!n||n>2048)return "INVALID_JSON";
  c=Command{};Parser p{data,data+n};if(!p.take('{'))return "INVALID_JSON";
  do{char k[32];if(!p.str(k,sizeof k)||!p.take(':'))return "INVALID_JSON";
    uint32_t f=0;bool ok=false;
    if(!strcmp(k,"op")){f=OP;ok=p.str(c.op,sizeof c.op);}
    else if(!strcmp(k,"boot_session")){f=SESSION;ok=p.str(c.session,sizeof c.session);}
    else if(!strcmp(k,"if_rev")){f=REV;ok=p.number(c.rev);}
    else if(!strcmp(k,"protocol")){f=PROTOCOL;ok=p.number(c.protocol);}
    else if(!strcmp(k,"page")){f=PAGE;ok=p.number(c.page);}
    else if(!strcmp(k,"name")){f=NAME;ok=p.str(c.name,sizeof c.name);}
    else if(!strcmp(k,"peer")){f=PEER;ok=p.str(c.peer,sizeof c.peer);}
    else if(!strcmp(k,"mode")){f=MODE;ok=p.number(c.mode);}
    else if(!strcmp(k,"enabled")){f=ENABLED;ok=p.boolean(c.enabled);}
    else if(!strcmp(k,"values")){f=VALUES;if(c.fields&f)return "DUPLICATE_FIELD";const char* e=p.values(c);if(e)return e;ok=true;}
    else return "UNKNOWN_FIELD";
    if(c.fields&f)return "DUPLICATE_FIELD";
    if(!ok)return "INVALID_JSON";
    c.fields|=f;
    if(p.take('}')){p.ws();if(p.p!=p.end||!(c.fields&OP))return "INVALID_JSON";return nullptr;}
  }while(p.take(','));return "INVALID_JSON";
}
inline const char* result(sscontrol::Result r){switch(r){
 case sscontrol::Result::Ok:return nullptr;case sscontrol::Result::Stale:return "STALE_REV";case sscontrol::Result::Unknown:return "UNKNOWN_FIELD";
 case sscontrol::Result::Duplicate:return "DUPLICATE_FIELD";case sscontrol::Result::Invalid:return "INVALID_VALUE";case sscontrol::Result::ConfirmRequired:return "CONFIRM_REQUIRED";
 case sscontrol::Result::UseAction:return "USE_ACTION";case sscontrol::Result::Busy:return "BUSY";
 }return "INTERNAL";}
inline bool match(const Command& c,uint32_t required,uint32_t optional=0){return (c.fields&required)==required && !(c.fields&~(required|optional));}
} // namespace ssapi
