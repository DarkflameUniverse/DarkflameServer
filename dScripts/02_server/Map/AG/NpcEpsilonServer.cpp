#include "NpcEpsilonServer.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void NpcEpsilonServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcEpsilonServer::OnMissionDialogueOK>();
}

void NpcEpsilonServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;

	//If we are completing the Nexus Force join mission, play the celebration for it:
	if (missionID == 1851) {
		GameMessages::StartCelebrationEffect celebration;
		celebration.target = target->GetObjectID();
		celebration.celebrationID = 22;
		celebration.SendToClient(target->GetSystemAddress());
	}
}
