#include "MinigameTreasureChestServer.h"
#include "ScriptedActivityComponent.h"
#include "TeamManager.h"
#include "EntityManager.h"
#include "dZoneManager.h"
#include "Loot.h"
#include "dServer.h"

void MinigameTreasureChestServer::OnUse(Entity* self, Entity* user) {
	auto* sac = self->GetComponent<ScriptedActivityComponent>();
	if (sac == nullptr)
		return;

	if (self->GetVar<bool>(u"used"))
		return;
	self->SetVar<bool>(u"used", true);
	// L_MINIGAME_TREASURE_CHEST_SERVER: bUsed opens the chest on the client and turns off its interact icon
	self->SetNetworkVar<bool>(u"bUsed", true);

	if (!IsPlayerInActivity(self, user->GetObjectID()))
		UpdatePlayer(self, user->GetObjectID());

	auto* team = TeamManager::Instance()->GetTeam(user->GetObjectID());
	uint32_t activityRating = CalculateActivityRating(self, user->GetObjectID());
	if (self->GetLOT() == frakjawChestId || Game::server->GetZoneID() == 1204) activityRating = team != nullptr ? team->members.size() : 1;
	Loot::DropActivityLoot(user, self->GetObjectID(), sac->GetActivityID(), activityRating);

	sac->PlayerRemove(user->GetObjectID());

	auto* zoneControl = Game::zoneManager->GetZoneControlObject();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEventServerSide(self, "Survival_Update", 0);
	}

	// A chest set to stay in the world (the Fire Temple's) is left open; the client only hides the others
	if (self->GetVar<bool>(u"StaysInWorld")) return;
	self->Smash(self->GetObjectID());
}

uint32_t MinigameTreasureChestServer::CalculateActivityRating(Entity* self, LWOOBJID playerID) {
	auto* team = TeamManager::Instance()->GetTeam(playerID);
	return team != nullptr ? team->members.size() * 100 : ActivityManager::CalculateActivityRating(self, playerID) * 100;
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
