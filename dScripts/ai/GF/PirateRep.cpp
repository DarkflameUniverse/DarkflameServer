#include "PirateRep.h"
#include "FlagComponent.h"
#include "Character.h"
#include "eMissionState.h"
#include "Entity.h"
#include "ePlayerFlag.h"

void PirateRep::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PirateRep::OnMissionDialogueOK>();
}

void PirateRep::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID == m_PirateRepMissionID && missionState >= eMissionState::READY_TO_COMPLETE) {
		auto* const flagComponent = target->GetComponent<FlagComponent>();
		if (flagComponent) {
			flagComponent->SetFlag(ePlayerFlag::GF_PIRATE_REP, true);
		}
	}
}
