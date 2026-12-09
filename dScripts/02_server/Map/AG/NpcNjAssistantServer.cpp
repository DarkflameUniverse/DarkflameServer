#include "NpcNjAssistantServer.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "InventoryComponent.h"
#include "MissionComponent.h"
#include "Item.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"

void NpcNjAssistantServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcNjAssistantServer::OnMissionDialogueOK>();
}

void NpcNjAssistantServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	if (missionID != mailMission) return;

	if (missionState == eMissionState::COMPLETE || missionState == eMissionState::READY_TO_COMPLETE) {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"switch", 0, 0, LWOOBJID_EMPTY, "").Send(target->GetSystemAddress());

		auto* inv = static_cast<InventoryComponent*>(target->GetComponent(eReplicaComponentType::INVENTORY));

		// If we are ready to complete our missions, we take the kit from you:
		if (inv && missionState == eMissionState::READY_TO_COMPLETE) {
			auto* id = inv->FindItemByLot(14397); //the kit's lot

			if (id != nullptr) {
				inv->RemoveItem(id->GetLot(), id->GetCount());
			}
		}
	} else if (missionState == eMissionState::AVAILABLE) {
		auto* missionComponent = static_cast<MissionComponent*>(target->GetComponent(eReplicaComponentType::MISSION));
		missionComponent->CompleteMission(mailAchievement, true);
	}
}
