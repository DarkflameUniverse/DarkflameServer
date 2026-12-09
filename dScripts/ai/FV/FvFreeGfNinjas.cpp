#include "FvFreeGfNinjas.h"
#include "Character.h"
#include "MissionComponent.h"
#include "eMissionState.h"

void FvFreeGfNinjas::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvFreeGfNinjas::OnMissionDialogueOK>();
	registrar.Register<&FvFreeGfNinjas::OnUse>();
}

void FvFreeGfNinjas::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID == 705 && missionState == eMissionState::AVAILABLE) {
		auto* missionComponent = target->GetComponent<MissionComponent>();
		if (missionComponent == nullptr)
			return;

		missionComponent->AcceptMission(701);
		missionComponent->AcceptMission(702);
		missionComponent->AcceptMission(703);
		missionComponent->AcceptMission(704);

		auto* character = target->GetCharacter();
		if (character != nullptr)
			character->SetPlayerFlag(68, true);
	} else if (missionID == 786) {
		auto* character = target->GetCharacter();
		if (character != nullptr)
			character->SetPlayerFlag(81, true);
	}
}

void FvFreeGfNinjas::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// To allow player who already have the mission to progress.
	auto* missionComponent = user->GetComponent<MissionComponent>();
	if (missionComponent == nullptr)
		return;

	if (missionComponent->GetMissionState(705) == eMissionState::ACTIVE) {
		auto* character = user->GetCharacter();
		if (character != nullptr)
			character->SetPlayerFlag(68, true);

		missionComponent->AcceptMission(701, true);
		missionComponent->AcceptMission(702, true);
		missionComponent->AcceptMission(703, true);
		missionComponent->AcceptMission(704, true);
	}
}
