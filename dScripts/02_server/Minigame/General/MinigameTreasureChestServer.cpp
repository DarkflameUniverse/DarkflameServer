#include "MinigameTreasureChestServer.h"
#include "ScriptedActivityComponent.h"
#include "TeamManager.h"
#include "EntityManager.h"
#include "dZoneManager.h"
#include "Loot.h"

void MinigameTreasureChestServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	ActivityManager::RegisterMessages(registrar);
	registrar.Register<&MinigameTreasureChestServer::OnUse>();
}

void MinigameTreasureChestServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* sac = self->GetComponent<ScriptedActivityComponent>();
	if (sac == nullptr)
		return;

	// onCheckUseRequirements: once bUsed is set nobody can use it again
	if (self->GetNetworkVar<bool>(u"bUsed"))
		return;
	self->SetNetworkVar<bool>(u"bUsed", true);

	if (!IsPlayerInActivity(self, user->GetObjectID()))
		UpdatePlayer(self, user->GetObjectID());

	// DistributeActivityRewards{ userID = player, bUseTeam = true }
	const auto activityRating = CalculateActivityRating(self, user->GetObjectID());
	for (auto* const player : Rewarded(user)) {
		Loot::DropActivityLoot(player, self->GetObjectID(), sac->GetActivityID(), activityRating);
	}

	sac->PlayerRemove(user->GetObjectID());

	// NotifyObject{ name = "Survival_Update", param1 = 0 } to the zone control (the waves managers take it as an event)
	auto* zoneControl = Game::zoneManager->GetZoneControlObject();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEventServerSide(self, "Survival_Update", 0);
	}
}

std::vector<Entity*> MinigameTreasureChestServer::Rewarded(Entity* user) {
	std::vector<Entity*> players;
	auto* const team = TeamManager::Instance()->GetTeam(user->GetObjectID());
	if (team) {
		for (const auto memberID : team->members) {
			if (auto* const member = Game::entityManager->GetEntity(memberID)) players.push_back(member);
		}
	}
	if (players.empty()) players.push_back(user);
	return players;
}

uint32_t MinigameTreasureChestServer::CalculateActivityRating(Entity* self, LWOOBJID playerID) {
	auto* team = TeamManager::Instance()->GetTeam(playerID);
	const auto size = team != nullptr ? static_cast<uint32_t>(team->members.size()) : 0;
	return size == 0 ? 1 : size;
}

void MinigameTreasureChestServer::OnStartup(Entity* self) {

	// BONS treasure chest thinks it's on FV, causing it to start a lobby
	if (Game::zoneManager->GetZoneID().GetMapID() == 1204) {
		auto* sac = self->GetComponent<ScriptedActivityComponent>();
		if (sac != nullptr) {
			sac->SetInstanceMapID(1204);
		}
	}
}
