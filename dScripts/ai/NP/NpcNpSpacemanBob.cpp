#include "NpcNpSpacemanBob.h"
#include "DestroyableComponent.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"

void NpcNpSpacemanBob::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcNpSpacemanBob::OnMissionDialogueOK>();
}

void NpcNpSpacemanBob::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionState == eMissionState::READY_TO_COMPLETE && missionID == 173) {
		DestroyableComponent* destroyable = static_cast<DestroyableComponent*>(target->GetComponent(eReplicaComponentType::DESTROYABLE));
		destroyable->SetImagination(6);
		MissionComponent* mission = static_cast<MissionComponent*>(target->GetComponent(eReplicaComponentType::MISSION));

		mission->CompleteMission(664);
	}
}
