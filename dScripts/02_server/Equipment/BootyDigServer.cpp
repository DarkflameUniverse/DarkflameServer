#include "BootyDigServer.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "RenderComponent.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "eMissionState.h"
#include "Loot.h"

void BootyDigServer::OnStartup(Entity* self) {
	auto* zoneControlObject = Game::entityManager->GetZoneControlEntity();
	if (zoneControlObject != nullptr) {
		zoneControlObject->OnFireEventServerSide(self, "CheckForPropertyOwner");
	}
}

void BootyDigServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&BootyDigServer::OnPlayerLoaded>();
	registrar.Register<&BootyDigServer::OnFireEventServerSide>();
}

void BootyDigServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	auto* zoneControlObject = Game::entityManager->GetZoneControlEntity();
	if (zoneControlObject != nullptr) {
		zoneControlObject->OnFireEventServerSide(self, "CheckForPropertyOwner");
	}
}

void
BootyDigServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;

	auto propertyOwner = self->GetNetworkVar<std::string>(u"PropertyOwnerID");
	auto* player = self->GetParentEntity();
	if (player == nullptr)
		return;

	if (args == "ChestReady" && (propertyOwner == std::to_string(LWOOBJID_EMPTY) || player->GetVar<bool>(u"bootyDug"))) {
		self->Smash(self->GetObjectID(), eKillType::SILENT);
	} else if (args == "ChestOpened") {
		// Make sure players only dig up one booty per instance
		player->SetVar<bool>(u"bootyDug", true);

		auto* missionComponent = player->GetComponent<MissionComponent>();
		if (missionComponent != nullptr) {
			auto* mission = missionComponent->GetMission(1881);
			if (mission != nullptr && (mission->GetMissionState() == eMissionState::ACTIVE || mission->GetMissionState() == eMissionState::COMPLETE_ACTIVE)) {
				mission->Progress(eMissionTaskType::SCRIPT, self->GetLOT());

				auto* renderComponent = self->GetComponent<RenderComponent>();
				if (renderComponent != nullptr)
					renderComponent->PlayEffect(7730, u"cast", "bootyshine");

				// Live dropped the booty chest's items before its coins (5 of 5), unlike other drops
				Loot::DropLoot(player, self->GetObjectID(), 231, 0, 0);
				Loot::DropLoot(player, self->GetObjectID(), 0, 75, 75);
			}
		}
	} else if (args == "ChestDead") {
		self->Smash(player->GetObjectID(), eKillType::SILENT);
	}
}
