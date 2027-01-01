#include "BootyDigServer.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "RenderComponent.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "eMissionState.h"
#include "Loot.h"

void BootyDigServer::OnStartup(Entity* self) {
	auto* zoneControlObject = Game::entityManager->GetZoneControlEntity();
	if (zoneControlObject != nullptr) {
		zoneControlObject->OnFireEvent(self, "CheckForPropertyOwner");
	}
}

void BootyDigServer::OnPlayerLoaded(Entity* self, Entity* player) {
	auto* zoneControlObject = Game::entityManager->GetZoneControlEntity();
	if (zoneControlObject != nullptr) {
		zoneControlObject->OnFireEvent(self, "CheckForPropertyOwner");
	}
}

void BootyDigServer::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {

	auto propertyOwner = self.GetNetworkVar<std::string>(u"PropertyOwnerID");
	auto* owner = self.GetParentEntity();
	if (owner == nullptr)
		return;

	// Other players see the chest too, but only the one who dug it up can use it
	if (owner != &player) return;

	if (event.args == "ChestReady" && (propertyOwner == std::to_string(LWOOBJID_EMPTY) || owner->GetVar<bool>(u"bootyDug"))) {
		self.Smash(self.GetObjectID(), eKillType::SILENT);
	} else if (event.args == "ChestOpened") {
		// Make sure players only dig up one booty per instance
		owner->SetVar<bool>(u"bootyDug", true);

		auto* missionComponent = owner->GetComponent<MissionComponent>();
		if (missionComponent != nullptr) {
			auto* mission = missionComponent->GetMission(1881);
			if (mission != nullptr && (mission->GetMissionState() == eMissionState::ACTIVE || mission->GetMissionState() == eMissionState::COMPLETE_ACTIVE)) {
				mission->Progress(eMissionTaskType::SCRIPT, self.GetLOT());

				auto* renderComponent = self.GetComponent<RenderComponent>();
				if (renderComponent != nullptr)
					renderComponent->PlayEffect(7730, u"cast", "bootyshine");

				Loot::DropLoot(owner, self.GetObjectID(), 231, 75, 75);
			}
		}
	} else if (event.args == "ChestDead") {
		self.Smash(owner->GetObjectID(), eKillType::SILENT);
	}
}
