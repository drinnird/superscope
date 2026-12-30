#include "bt_wizard.h"
#include <cassert>
#include <cstdio>
using namespace ssbt;
int main(){
  using S=WizardStage;
  // Old connected peer must not count as success for a requested new one.
  assert(wizardStage(false,true,false,false,true,false,true,true,true,false)==S::Switching);
  assert(wizardStage(false,false,false,false,false,false,true,true,false,false)==S::Failed);
  assert(wizardStage(false,false,true,true,false,false,false,false,false,false)==S::StoppingScan);
  assert(wizardStage(false,false,false,true,false,true,false,false,false,false)==S::Connecting);
  assert(wizardStage(false,false,false,true,false,false,false,false,false,true)==S::Connecting);
  assert(wizardStage(false,false,false,true,true,true,true,true,true,false)==S::Disconnecting);
  assert(wizardStage(false,false,false,true,false,false,true,false,false,false)==S::Connected);
  assert(wizardStage(false,false,false,true,false,false,true,true,false,false)==S::Streaming);
  assert(wizardStage(false,false,false,true,false,false,true,true,true,false)==S::Failed);
  assert(wizardStage(false,false,false,true,false,false,false,false,false,false)==S::Failed);
  assert(wizardStage(true,true,true,true,true,true,true,true,false,true)==S::TeardownBlocked);
  assert(wizardSucceeded(S::Connected)&&wizardSucceeded(S::Streaming));
  assert(!wizardSucceeded(S::Switching)&&!wizardSucceeded(S::Failed));
  assert(wizardBusy(S::Switching)&&wizardBusy(S::StoppingScan)&&wizardBusy(S::Connecting)&&wizardBusy(S::Disconnecting));
  assert(!wizardBusy(S::Connected)&&!wizardBusy(S::Streaming)&&!wizardBusy(S::Failed)&&!wizardBusy(S::TeardownBlocked));
  puts("PASS: wizard progress, selected-peer matching, cancellation and terminal classification");
}
