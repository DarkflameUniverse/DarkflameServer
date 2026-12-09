#include "NsJohnnyMissionServer.h"
#include "MissionComponent.h"
#include "eMissionState.h"

void NsJohnnyMissionServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NsJohnnyMissionServer::OnMissionDialogueOK>();
}

void NsJohnnyMissionServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID == 773 && missionState <= eMissionState::ACTIVE) {
		auto* missionComponent = target->GetComponent<MissionComponent>();
		if (missionComponent != nullptr) {
			missionComponent->AcceptMission(774);
			missionComponent->AcceptMission(775);
			missionComponent->AcceptMission(776);
			missionComponent->AcceptMission(777);
		}
	}
}
