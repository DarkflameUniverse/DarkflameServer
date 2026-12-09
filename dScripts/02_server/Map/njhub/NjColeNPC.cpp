#include "NjColeNPC.h"
#include "EntityManager.h"
#include "MissionComponent.h"
#include "InventoryComponent.h"
#include "eMissionState.h"

void NjColeNPC::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NjNPCMissionSpinjitzuServer::RegisterMessages(registrar);
	registrar.Register<&NjColeNPC::OnEmoteReceived>();
	registrar.Register<&NjColeNPC::OnMissionDialogueOK>();
}

void NjColeNPC::OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg) {
	[[maybe_unused]] int32_t emote = msg.emoteID;
	[[maybe_unused]] Entity* target = Game::entityManager->GetEntity(msg.senderID);
	if (emote != 393) {
		return;
	}

	auto* inventoryComponent = target->GetComponent<InventoryComponent>();

	if (inventoryComponent == nullptr) {
		return;
	}

	if (!inventoryComponent->IsEquipped(14499) && !inventoryComponent->IsEquipped(16644)) {
		return;
	}

	auto* missionComponent = target->GetComponent<MissionComponent>();

	if (missionComponent == nullptr) {
		return;
	}

	missionComponent->ForceProgressTaskType(1818, 1, 1);
}

void NjColeNPC::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	NjNPCMissionSpinjitzuServer::OnMissionDialogueOK(self, target, missionID, missionState);

	if (missionID == 1818 && missionState >= eMissionState::READY_TO_COMPLETE) {
		auto* missionComponent = target->GetComponent<MissionComponent>();
		auto* inventoryComponent = target->GetComponent<InventoryComponent>();

		if (missionComponent == nullptr || inventoryComponent == nullptr) {
			return;
		}

		if (inventoryComponent->GetLotCount(14499) > 0) {
			inventoryComponent->RemoveItem(14499, 1, eInventoryType::ALL);
		} else {
			return;
		}

		inventoryComponent->AddItem(16644, 1, eLootSourceType::NONE);
	}
}
