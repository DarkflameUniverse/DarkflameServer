#include "NpcWispServer.h"
#include "InventoryComponent.h"
#include "dZoneManager.h"
#include "Entity.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "eMissionState.h"
#include "Spawner.h"
#include "SpawnerMessages.h"

void NpcWispServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcWispServer::OnMissionDialogueOK>();
}

void NpcWispServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID != 1849 && missionID != 1883)
		return;

	auto* inventory = target->GetComponent<InventoryComponent>();
	if (inventory == nullptr)
		return;

	LOT maelstromVacuumLot = 14592;
	auto* maelstromVacuum = inventory->FindItemByLot(maelstromVacuumLot);

	// For the daily we add the maelstrom vacuum if the player doesn't have it yet
	if (missionID == 1883 && (missionState == eMissionState::AVAILABLE || missionState == eMissionState::COMPLETE_AVAILABLE)
		&& maelstromVacuum == nullptr) {
		inventory->AddItem(maelstromVacuumLot, 1, eLootSourceType::NONE);
	} else if (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE) {
		inventory->RemoveItem(maelstromVacuumLot, 1, eInventoryType::ALL);
	}

	// Next up hide or show the samples based on the mission state
	int32_t visible = 1;
	if (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE) {
		visible = 0;
	}

	auto groups = missionID == 1849
		? std::vector<std::string> { "MaelstromSamples" }
	: std::vector<std::string>{ "MaelstromSamples", "MaelstromSamples2ndary1", "MaelstromSamples2ndary2" };

	for (const auto& group : groups) {
		for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName(group)) {
			GameMessages::SpawnerGetAllObjectIDsSpawned spawned;
			spawned.Send(spawner);
			for (const auto objId : spawned.objects)
			GameMessages::NotifyClientObject(objId, u"SetVisibility", visible, 0, target->GetObjectID(), "").Send(target->GetSystemAddress());
		}
	}
}
