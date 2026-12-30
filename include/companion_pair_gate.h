#pragma once
#include <cstdint>
#include <cstring>
namespace ssapi {
// One-shot, main-task policy for the experimental service. A successful SDK
// security-protected open is required in addition to fresh numeric comparison.
// No persisted phone allowlist or reuse of an old connection in this bench build.
struct PairGate {
  static constexpr uint32_t WINDOW=60000, CONFIRM_WINDOW=25000;
  uint8_t peer[6]{};
  uint32_t armedAt=0, promptAt=0, number=0;
  bool used=false, armed=false, prompted=false, confirmed=false, authenticated=false, admitted=false;
  bool matches(const uint8_t* p)const{return p&&memcmp(peer,p,6)==0;}
  bool live(uint32_t now)const{return armed&&(admitted||uint32_t(now-armedAt)<WINDOW);}
  bool arm(const uint8_t* p,uint32_t now){
    const uint8_t zero[6]{};if(used||!p||!memcmp(p,zero,6))return false;
    memcpy(peer,p,6);used=armed=true;armedAt=now;return true;
  }
  void revoke(){armed=false;prompted=false;confirmed=false;authenticated=false;}
  bool prompt(const uint8_t* p,uint32_t code,uint32_t now){
    if(!live(now)||!matches(p)||prompted||confirmed||admitted||code>999999)return false;
    prompted=true;number=code;promptAt=now;return true;
  }
  bool confirm(uint32_t code,uint32_t now){
    if(!live(now)||!prompted||confirmed||uint32_t(now-promptAt)>=CONFIRM_WINDOW||code!=number)return false;
    prompted=false;confirmed=true;return true;
  }
  bool auth(const uint8_t* p,bool ok,uint32_t now){
    if(!live(now)||!matches(p)||!confirmed||admitted||!ok)return false;
    authenticated=true;return true;
  }
  bool admit(const uint8_t* p,bool sdkSecureOpen,uint32_t now){
    if(!live(now)||!matches(p)||!confirmed||!authenticated||admitted||!sdkSecureOpen)return false;
    admitted=true;return true;
  }
  bool promptExpired(uint32_t now)const{return prompted&&uint32_t(now-promptAt)>=CONFIRM_WINDOW;}
};
inline int hexDigit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
inline bool parsePeer(const char* text,uint8_t* dst){
  if(!text||!dst||strlen(text)!=17)return false;
  for(unsigned i=0;i<6;++i){int a=hexDigit(text[3*i]),b=hexDigit(text[3*i+1]);if(a<0||b<0||(i<5&&text[3*i+2]!=':'))return false;dst[i]=uint8_t(a*16+b);}return true;
}
inline bool parseCode(const char* text,uint32_t& code){
  if(!text||strlen(text)!=6)return false;
  code=0;for(unsigned i=0;i<6;++i){if(text[i]<'0'||text[i]>'9')return false;code=code*10+unsigned(text[i]-'0');}return true;
}
}
