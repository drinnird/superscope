#include "settings_backend.h"
#include <cassert>
#include <cstdio>
using namespace sscontrol;
int main(){
 Settings s; bool muted=DEFAULT_USER_MUTE; assert(!muted&&s.volumePopup); Backend b; Snapshot x;
 assert(b.observe(capture(s,muted,false))); assert(b.rev==1);
 assert(!b.observe(capture(s,muted,false)));
 // All schema entries unique, every live field can be read and written.
 for(size_t i=0;i<count;++i){
   assert(find(schema[i].key)==int(i));
   Edit e{schema[i].key,b.state.value[i]};
   auto r=b.propose(b.rev,&e,1,x);
   assert(r==(schema[i].policy==Policy::Live?Result::Ok:schema[i].policy==Policy::ConfirmReboot?Result::ConfirmRequired:Result::UseAction));
   if(schema[i].policy==Policy::Live){
     Settings t;bool m=false;materialize(x,t,m);assert(equal(x,capture(t,m,false)));
   }
 }
 Edit good[]={{"mode",3},{"gain_db.3",20},{"idle_minutes",10},{"brightness_pct",90},{"mute",1}};
 assert(b.propose(1,good,5,x)==Result::Ok);assert(b.rev==1);materialize(x,s,muted);assert(s.mode==3&&s.gain[3]==20&&s.idleMinutes==10&&s.brightness==90&&muted);
 assert(b.observe(capture(s,muted,false)));assert(b.rev==2);
 assert(b.propose(1,good,5,x)==Result::Stale);
 Edit bad[]={{"mode",2},{"idle_minutes",11}};auto prev=x;
 assert(b.propose(2,bad,2,x)==Result::Invalid);assert(equal(prev,x));assert(s.mode==3);
 Edit ceiling{"gain_ceiling_db",12};assert(b.propose(2,&ceiling,1,x)==Result::Ok);assert(x.value[find("gain_db.3")]==12);
 Edit high[]={{"gain_ceiling_db",12},{"gain_db.3",20}};assert(b.propose(2,high,2,x)==Result::Invalid);
 Edit unknown{"unknown_key",50};assert(b.propose(2,&unknown,1,x)==Result::Unknown);
 Edit confirm{"microphone_enabled",1};assert(b.propose(2,&confirm,1,x)==Result::ConfirmRequired);
 Edit action{"audio_test_loop",1};assert(b.propose(2,&action,1,x)==Result::UseAction);
 Edit dup[]={{"mode",1},{"mode",2}};assert(b.propose(2,dup,2,x)==Result::Duplicate);
 assert(b.propose(2,good,5,x,true)==Result::Busy);
 Edit invalidBool{"mute",2};assert(b.propose(2,&invalidBool,1,x)==Result::Invalid);
 // Local edits and safety clamps also invalidate stale remote commands.
 s.mode=4;assert(b.observe(capture(s,muted,false)));assert(b.rev==3);
 s.gain[3]=6;assert(b.observe(capture(s,muted,false)));assert(b.rev==4);
 assert(b.observe(capture(s,muted,true)));assert(b.rev==5);
 Edit levels[]={{"volume_pct",85},{"notification_volume_pct",45},{"gain_ceiling_db",60},{"gain_db.4",60}};
 assert(b.propose(b.rev,levels,4,x)==Result::Ok); materialize(x,s,muted);
 assert(s.volume==85&&s.notification==45&&s.gain[4]==60&&s.gain[3]==6);
 assert(b.observe(capture(s,muted,true)));
 Edit tooLoud{"volume_pct",101};assert(b.propose(b.rev,&tooLoud,1,x)==Result::Invalid);
 Edit tooMuch{"notification_volume_pct",51};assert(b.propose(b.rev,&tooMuch,1,x)==Result::Invalid);
 Edit tooHigh{"gain_db.4",61};assert(b.propose(b.rev,&tooHigh,1,x)==Result::Invalid);
 Edit noChange{"volume_pct",85};assert(b.propose(b.rev,&noChange,1,x)==Result::Ok);assert(equal(b.state,x));
 assert(!b.observe(x));
 Edit popup{"volume_popup",0};assert(b.propose(b.rev,&popup,1,x)==Result::Ok);materialize(x,s,muted);assert(!s.volumePopup&&capture(s,muted,true).value[find("volume_popup")]==0);
 assert(schema[find("volume_popup")].persistent&& !schema[find("mute")].persistent);
 Edit resolution{"visual_resolution",2};assert(b.propose(b.rev,&resolution,1,x)==Result::Ok);materialize(x,s,muted);assert(s.visualResolution==2);
 resolution.value=3;assert(b.propose(b.rev,&resolution,1,x)==Result::Invalid);
 assert(Settings{}.visualResolution==1&&count==43);
 puts("Settings backend: all tests passed (43 fields)");
}
