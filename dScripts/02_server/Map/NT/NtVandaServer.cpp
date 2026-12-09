#include "NtVandaServer.h"
#include "InventoryComponent.h"
#include "eMissionState.h"

void NtVandaServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NtBcSubmitServer::RegisterMessages(registrar);
	registrar.Register<&NtVandaServer::OnMissionDialogueOK>();
}

void NtVandaServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;

	// Removes the alien parts after completing the mission
	if (missionID == m_AlienPartMissionID && missionState == eMissionState::READY_TO_COMPLETE) {
		auto* inventoryComponent = target->GetComponent<InventoryComponent>();
		for (const auto& alienPartLot : m_AlienPartLots) {
			inventoryComponent->RemoveItem(alienPartLot, 1, eInventoryType::ALL);
		}
	}
	NtBcSubmitServer::OnMissionDialogueOK(self, target, missionID, missionState);
}
