#include "RemoveRentalGear.h"
#include "FlagComponent.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "eMissionState.h"
#include "Character.h"
#include "eReplicaComponentType.h"
#include "ePlayerFlag.h"

/*
--------------------------------------------------------------
--Removes the rental gear from the player on mission turn in
--
--created mrb ... 5 / 25 / 11
--updated abeechler 6 / 27 / 11 ... Add session flag resetting for set equips
--ported Max 21/07/2020
--------------------------------------------------------------
--add missionID configData to the object in HF to remove this
--gear what the specified mission is completed
--------------------------------------------------------------
*/

void RemoveRentalGear::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RemoveRentalGear::OnMissionDialogueOK>();
}

void RemoveRentalGear::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID != defaultMission && missionID != 313) return;

	if (missionState == eMissionState::COMPLETE || missionState == eMissionState::READY_TO_COMPLETE) {
		auto inv = static_cast<InventoryComponent*>(target->GetComponent(eReplicaComponentType::INVENTORY));
		if (!inv) return;

		//remove the inventory items
		for (int item : gearSets) {
			auto* id = inv->FindItemByLot(item);
			if (id) {
				inv->UnEquipItem(id);
				inv->RemoveItem(id->GetLot(), id->GetCount(), eInventoryType::ALL);
			}
		}

		//reset the equipment flag
		auto* const flagComponent = target->GetComponent<FlagComponent>();
		if (flagComponent) flagComponent->SetFlag(ePlayerFlag::EQUPPED_TRIAL_FACTION_GEAR, false);
	}
}
