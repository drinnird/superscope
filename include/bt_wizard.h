#pragma once

namespace ssbt {
// Presentation only: never authorizes a peer or starts a radio operation.
enum class WizardStage { Switching, StoppingScan, Connecting, Disconnecting, Connected, Streaming, Failed, TeardownBlocked };
inline WizardStage wizardStage(bool teardownBlocked, bool switching, bool stoppingScan,
                               bool targetMatches, bool stopping, bool connecting,
                               bool connected, bool streaming, bool manualStop, bool retrying) {
  if(teardownBlocked) return WizardStage::TeardownBlocked;
  if(switching) return WizardStage::Switching;
  if(stoppingScan) return WizardStage::StoppingScan;
  if(!targetMatches) return WizardStage::Failed;
  if(stopping) return WizardStage::Disconnecting;
  if(manualStop) return WizardStage::Failed;
  if(connected) return streaming?WizardStage::Streaming:WizardStage::Connected;
  if(connecting||retrying) return WizardStage::Connecting;
  return WizardStage::Failed;
}
inline bool wizardSucceeded(WizardStage stage) {
  return stage==WizardStage::Connected||stage==WizardStage::Streaming;
}
inline bool wizardBusy(WizardStage stage) {
  return stage==WizardStage::Switching||stage==WizardStage::StoppingScan||
         stage==WizardStage::Connecting||stage==WizardStage::Disconnecting;
}
}
