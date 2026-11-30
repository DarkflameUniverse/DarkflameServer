#include "EarthTransPillars.h"

#include <algorithm>

#include "Entity.h"
#include "EntityManager.h"
#include "MovingPlatformComponent.h"

namespace {
	void GoToWaypoint(Entity* self, const uint32_t index) {
		if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->GotoWaypoint(index);
	}

	// AddTimerWithCancel
	void CheckOnPlayersLater(Entity* self) {
		self->CancelTimer("CheckOnPlayers");
		self->AddTimer("CheckOnPlayers", 5.0f);
	}
}

void EarthTransPillars::OnFireEventServerSide(Entity* self, Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3) {
	// The player who sent it, if it still exists
	if (!sender) return;
	const auto playerID = sender->GetObjectID();

	if (args == "PlayerOnPillar") {
		auto players = self->GetVar<std::vector<LWOOBJID>>(u"pTable");
		if (std::ranges::find(players, playerID) != players.end()) return;
		players.push_back(playerID);
		self->SetVar<std::vector<LWOOBJID>>(u"pTable", players);
		// Not moving yet: down it goes
		if (!self->GetVar<bool>(u"Moving")) {
			GoToWaypoint(self, 1);
			self->SetVar<bool>(u"Moving", true);
			CheckOnPlayersLater(self);
		}
	} else if (args == "PlayerOffPillar") {
		if (self->GetVar<bool>(u"Moving")) {
			auto players = self->GetVar<std::vector<LWOOBJID>>(u"pTable");
			const auto it = std::ranges::find(players, playerID);
			if (it != players.end()) players.erase(it);
			self->SetVar<std::vector<LWOOBJID>>(u"pTable", players);
			// Others are still on it
			if (!players.empty()) return;
		}
		MovePillarUp(self);
	}
}

void EarthTransPillars::MovePillarUp(Entity* self) {
	GoToWaypoint(self, 0);
	self->SetVar<bool>(u"Moving", false);
	self->CancelTimer("CheckOnPlayers");
}

void EarthTransPillars::OnTimerDone(Entity* self, std::string timerName) {
	if (timerName != "CheckOnPlayers" || !self->GetVar<bool>(u"Moving")) return;

	// The first player on it that no longer exists is taken off it
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"pTable");
	const auto gone = std::ranges::find_if(players, [](const LWOOBJID id) { return Game::entityManager->GetEntity(id) == nullptr; });
	if (gone != players.end()) players.erase(gone);
	self->SetVar<std::vector<LWOOBJID>>(u"pTable", players);
	if (players.empty()) MovePillarUp(self);
	else CheckOnPlayersLater(self);
}
