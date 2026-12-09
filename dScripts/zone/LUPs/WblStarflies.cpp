#include "WblStarflies.h"

#include "Entity.h"
#include "EntityManager.h"
#include "eMissionState.h"
#include "MovingPlatformComponent.h"

void WblStarflies::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WblStarflies::OnMissionDialogueOK>();
}

void WblStarflies::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionState != eMissionState::COMPLETE && missionState != eMissionState::READY_TO_COMPLETE) return;
	for (auto* starfly : Game::entityManager->GetEntitiesInGroup("Starflies")) {
		if (starfly == self) continue;
		if (auto* movingPlatform = starfly->GetComponent<MovingPlatformComponent>()) movingPlatform->StartPathing();
	}
}
