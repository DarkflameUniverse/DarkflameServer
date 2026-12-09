#include "ZoneAgSpiderQueen.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "ZoneAgProperty.h"
#include "DestroyableComponent.h"
#include "EntityInfo.h"

void ZoneAgSpiderQueen::SetGameVariables(Entity* self) {
	ZoneAgProperty::SetGameVariables(self);

	// Disable property flags
	self->SetVar<int32_t>(defeatedProperyFlag, 0);
	self->SetVar<int32_t>(placedModelFlag, 0);
	self->SetVar<uint32_t>(guardFirstMissionFlag, 0);
	self->SetVar<uint32_t>(guardMissionFlag, 0);
	self->SetVar<uint32_t>(brickLinkMissionIDFlag, 0);
}

void ZoneAgSpiderQueen::OnStartup(Entity* self) {
	LoadInstance(self);

	SpawnSpots(self);
	StartMaelstrom(self, nullptr);
}

void ZoneAgSpiderQueen::BasePlayerLoaded(Entity* self, Entity* player) {
	ActivityManager::UpdatePlayer(self, player->GetObjectID());
	ActivityManager::TakeActivityCost(self, player->GetObjectID());

	// Make sure the player has full stats when they join
	auto* playerDestroyableComponent = player->GetComponent<DestroyableComponent>();
	if (playerDestroyableComponent != nullptr) {
		playerDestroyableComponent->SetImagination(playerDestroyableComponent->GetMaxImagination());
		playerDestroyableComponent->SetArmor(playerDestroyableComponent->GetMaxArmor());
		playerDestroyableComponent->SetHealth(playerDestroyableComponent->GetMaxHealth());
	}

	self->SetNetworkVar(u"unclaimed", true);
	GameMessages::NotifyClientObject(self->GetObjectID(), u"maelstromSkyOn", 0, 0, LWOOBJID_EMPTY, "").Send(player->GetSystemAddress());
}

void ZoneAgSpiderQueen::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	ZoneAgProperty::RegisterMessages(registrar);
	ActivityManager::RegisterMessages(registrar);
	registrar.Register<&ZoneAgSpiderQueen::OnFireEventServerSide>();
	registrar.Register<&ZoneAgSpiderQueen::OnPlayerExit>();
	registrar.Register<&ZoneAgSpiderQueen::OnTimerDone>();
}

void
ZoneAgSpiderQueen::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "ClearProperty") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"PlayCinematic", 0, 0, LWOOBJID_EMPTY, destroyedCinematic).Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->AddTimer("tornadoOff", 0.5f);
	} else {
		ZoneAgProperty::BaseOnFireEventServerSide(self, sender, args);
	}
}

void ZoneAgSpiderQueen::OnPlayerExit(Entity* self, GameMessages::PlayerExit& msg) {
	[[maybe_unused]] Entity* player = msg.player;
	UpdatePlayer(self, player->GetObjectID(), true);
}

void ZoneAgSpiderQueen::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;

	// Disable some stuff from the regular property
	if (timerName == "BoundsVisOn" || timerName == "GuardFlyAway" || timerName == "ShowVendor")
		return;

	if (timerName == "killSpider") {
		auto spawnTargets = Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(LandTargetGroup));
		for (auto* spawnTarget : spawnTargets) {
			EntityInfo info{};

			info.spawnerID = spawnTarget->GetObjectID();
			info.pos = spawnTarget->GetPosition();
			info.rot = spawnTarget->GetRotation();
			info.lot = chestObject;
			info.settings.Insert(u"parent_tag", self->GetObjectID());

			auto* chest = Game::entityManager->CreateEntity(info);
			Game::entityManager->ConstructEntity(chest);
		}
	}

	ZoneAgProperty::BaseTimerDone(self, timerName);
}
