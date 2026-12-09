#include "SpawnGryphonServer.h"
#include "InventoryComponent.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "eTerminateType.h"

void SpawnGryphonServer::SetVariables(Entity* self) {
	self->SetVar<LOT>(u"petLOT", 12433);
	self->SetVar<std::string>(u"petType", "gryphon");
	self->SetVar<uint32_t>(u"maxPets", 2);
	self->SetVar<std::u16string>(u"spawnAnim", u"spawn");
	self->SetVar<std::u16string>(u"spawnCinematic", u"SentinelPet");
}

void SpawnGryphonServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	SpawnPetBaseServer::RegisterMessages(registrar);
	registrar.Register<&SpawnGryphonServer::OnUse>();
}

void SpawnGryphonServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* missionComponent = user->GetComponent<MissionComponent>();
	auto* inventoryComponent = user->GetComponent<InventoryComponent>();

	// Little extra for handling the case of the egg being placed the first time
	if (missionComponent != nullptr && inventoryComponent != nullptr
		&& missionComponent->GetMissionState(1391) == eMissionState::ACTIVE) {
		inventoryComponent->RemoveItem(12483, inventoryComponent->GetLotCount(12483), eInventoryType::ALL);
		GameMessages::TerminateInteraction(user->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
		return;
	}

	SpawnPetBaseServer::OnUse(self, event);
}
