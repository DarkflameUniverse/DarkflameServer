#include "FvFong.h"
#include "Darkitect.h"
#include "eMissionState.h"

void FvFong::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvFong::OnMissionDialogueOK>();
}

void FvFong::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID == 734 && missionState == eMissionState::READY_TO_COMPLETE) {
		Darkitect Baron;
		Baron.Reveal(self, target);
	}
}
