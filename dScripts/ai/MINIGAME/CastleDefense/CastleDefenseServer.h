#pragma once
#include "ActivityManager.h"
#include "ScriptMessages.h"

#include <map>
#include <string>
#include <vector>

namespace GameMessages {
	struct PlayerAddedToLocalTeam;
}

/**
 * The Castle Defense prototype's zone control (zone 51, LOT 14231): two teams build castle walls, and every second each
 * team scores a point for each of its walls that stands built (the walls of team n are in group Teamn). The first to
 * 3960 points wins; everyone is then asked to play again, and whoever has not answered within 30 seconds is put into
 * the next game anyway. Players spawn at Spawn<team>_<n>, n being their place in their team.
 */
class CastleDefenseServer : public ActivityManager {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg);
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnPlayerAddedToLocalTeam(Entity* self, GameMessages::PlayerAddedToLocalTeam& msg);
	void OnPlayerExit(Entity* self, GameMessages::PlayerExit& msg);
	void OnPlayerResurrected(Entity* self, Entity* player) override;
	// A client's FireEventServerSide (CheckPlayerCount) or an object's FireEvent (a wall's incSuperShotTbl, a
	// catapult's resetSuperShotTbl)
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);
	void OnActivityTimerUpdate(Entity* self, const std::string& name, float_t timeRemaining, float_t elapsedTime) override;
	void OnActivityTimerDone(Entity* self, const std::string& name) override;

	// The original script's limits
	static constexpr int32_t ScoreLimit = 3960;
	static constexpr int32_t MaxSuperShot = 5;
	static constexpr LOT CannonballLOT = 16748;
	static constexpr int32_t WinCountdown = 30;

	struct TeamScore {
		int32_t score{};
		int32_t limitPercent{};
	};

	struct GameState {
		std::vector<LWOOBJID> players;
		std::vector<LWOOBJID> queuedPlayers;
		// The players of each team (team n at n - 1), in the order they joined; nobody is ever taken off
		std::vector<std::vector<LWOOBJID>> teams{ 2 };
		// By team name (Team1, Team2)
		std::map<std::string, TeamScore> teamScores;
		bool gameOver = false;
		bool queueingChar = true;
		// How many walls each player built since their last super shot (5 at most)
		std::map<LWOOBJID, int32_t> superShots;
	};

	// The game of this zone control object (made on first use)
	GameState& GetGame(const Entity* self) { return m_Games[self->GetObjectID()]; }

	// A player's super shot count (0 without one), as the zone control object's superShotTable
	int32_t GetSuperShotCount(const Entity* self, LWOOBJID player);

	// The network variable the client's script reads
	static constexpr const char16_t* NumberOfPlayersVariable = u"NumberOfPlayers";
private:
	void ProcessPlayerCount(Entity* self);
	void ProcessReturningPlayer(Entity* self, Entity* player);
	void StartIdlePlayers(Entity* self);
	void StartGame(Entity* self);
	void RestartPlayer(Entity* self, Entity* player);
	void CalculateScoreTally(Entity* self);
	void WinCheck(Entity* self);
	void SetPlayerSpawnPoints(Entity* self, Entity* player);
	void ExitBox(Entity* self, Entity* player);

	static void ResetStats(Entity* player);
	static void RemoveActivityItems(Entity* player);
	static void FireClientEvent(Entity* self, const std::u16string& args, int32_t param2, const Entity* player = nullptr);
	static void TransferToLastNonInstance(Entity* player);

	std::map<LWOOBJID, GameState> m_Games;
};
