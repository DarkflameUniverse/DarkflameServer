#include "NpcCowboyServer.h"
#include "eMissionState.h"
#include "InventoryComponent.h"
#include "dZoneManager.h"
#include "ObjectMessages.h"
#include "SpawnerMessages.h"

void NpcCowboyServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcCowboyServer::OnMissionDialogueOK>();
}

void NpcCowboyServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID != 1880) {
		return;
	}

	auto* inventoryComponent = target->GetComponent<InventoryComponent>();

	if (inventoryComponent == nullptr) {
		return;
	}

	if (missionState == eMissionState::COMPLETE_ACTIVE ||
		missionState == eMissionState::ACTIVE ||
		missionState == eMissionState::AVAILABLE ||
		missionState == eMissionState::COMPLETE_AVAILABLE) {
		if (inventoryComponent->GetLotCount(14378) == 0) {
			inventoryComponent->AddItem(14378, 1, eLootSourceType::NONE);
		}
	} else if (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE) {
		inventoryComponent->RemoveItem(14378, 1, eInventoryType::ALL);
	}

	// Next up hide or show the samples based on the mission state
	int32_t visible = 1;
	if (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE) {
		visible = 0;
	}

	for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName("PlungerGunTargets")) {
		GameMessages::SpawnerGetAllObjectIDsSpawned spawned;
		spawned.Send(spawner);
		for (const auto entity : spawned.objects)
			GameMessages::NotifyClientObject(entity, u"SetVisibility", visible, 0, target->GetObjectID(), "").Send(target->GetSystemAddress());
	}
}
