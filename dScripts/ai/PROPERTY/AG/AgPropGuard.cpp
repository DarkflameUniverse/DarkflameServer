#include "AgPropGuard.h"
#include "FlagComponent.h"
#include "GameMessages.h"
#include "Entity.h"
#include "Character.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "MissionComponent.h"
#include "Item.h"
#include "eMissionState.h"
#include "EffectsMessages.h"

void AgPropGuard::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgPropGuard::OnMissionDialogueOK>();
}

void AgPropGuard::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	auto* const flagComponent = target->GetComponent<FlagComponent>();
	auto* missionComponent = target->GetComponent<MissionComponent>();
	auto* inventoryComponent = target->GetComponent<InventoryComponent>();

	const auto state = missionComponent->GetMissionState(320);
	if (missionID == 768 && missionState == eMissionState::AVAILABLE) {
		// Players who have not touched the orb yet get a camera pan showing where it is.
		if (flagComponent && !flagComponent->GetFlag(71)) {
			GameMessages::PlayCinematic cinematic;
			cinematic.target = target->GetObjectID();
			cinematic.pathName = u"MissionCam";
			cinematic.Send(target->GetSystemAddress());
		}
	} else if (missionID == 768 && missionState >= eMissionState::READY_TO_COMPLETE) {
		//remove the inventory items
		for (int item : gearSets) {
			auto* id = inventoryComponent->FindItemByLot(item);

			if (id) {
				inventoryComponent->UnEquipItem(id);
				inventoryComponent->RemoveItem(id->GetLot(), id->GetCount(), eInventoryType::ALL);
			}
		}
	} else if (
		(missionID == 320 && state == eMissionState::AVAILABLE) /*||
		(state == eMissionState::COMPLETE && missionID == 891 && missionState == eMissionState::READY_TO_COMPLETE)*/
		) {
		//GameMessages::SendNotifyClientObject(Game::entityManager->GetZoneControlEntity()->GetObjectID(), u"GuardChat", target->GetObjectID(), 0, target->GetObjectID(), "", target->GetSystemAddress());

		auto* const flagComponent = target->GetComponent<FlagComponent>();
		if (flagComponent) flagComponent->SetFlag(113, true);

		Game::entityManager->GetZoneControlEntity()->AddTimer("GuardFlyAway", 1.0f);
	}
}
