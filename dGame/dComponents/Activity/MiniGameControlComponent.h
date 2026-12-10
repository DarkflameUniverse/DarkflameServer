#ifndef __MINIGAMECONTROLCOMPONENT__H__
#define __MINIGAMECONTROLCOMPONENT__H__

#include "ActivityComponent.h"
#include "RakNetTypes.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

#include <set>
#include <string>
#include <vector>

namespace GameMessages {
	struct PlayerExit;
}

/**
 * Minigame control (50), the zone control object's: an activity component as in the client (LWOMinigameComponent),
 * which also sends what an activity sends.
 *
 * It also keeps the minigame's teams. The client knows them only from MiniGameUpdateClient, which this sends to
 * everyone on each change and, whole, to a player who loads in later; the client's minigame team precondition (12)
 * asks it for the player's team. Teams are numbered from 1; team 0 is no team.
 */
class MiniGameControlComponent final : public ActivityComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::MINI_GAME_CONTROL;

	MiniGameControlComponent(Entity* parent, const int32_t componentID);

	// New, empty teams (every player leaves its team), as the client makes them for this update
	void SetParameters(uint32_t numTeams, uint32_t playersPerTeam);
	uint32_t GetNumTeams() const { return static_cast<uint32_t>(m_Teams.size()); }
	uint32_t GetPlayersPerTeam() const { return m_PlayersPerTeam; }

	// Puts the player in a team, leaving the one it is in. Team 0 picks as the client does: the first empty team, else
	// the one with the fewest players that has room. The team the player is in, or 0 when the team doesn't exist or
	// is full (the player then stays where it was).
	uint32_t SetPlayerTeam(LWOOBJID playerID, uint32_t teamID = 0);

	// Takes the player out of its team; false when it was in none
	bool RemovePlayer(LWOOBJID playerID);

	// The player's team, or 0
	uint32_t GetPlayerTeam(LWOOBJID playerID) const;

	// The players in a team (none for a team that doesn't exist)
	std::vector<LWOOBJID> GetTeamPlayers(uint32_t teamID) const;

	void SetTeamColor(uint32_t teamID, int32_t color);
	int32_t GetTeamColor(uint32_t teamID) const;

	// A player finished loading: its client (at this address) gets the teams as they are
	void OnPlayerLoaded(const SystemAddress& playerAddress) const;

	// A player left the zone: out of its team
	void OnPlayerRemoved(LWOOBJID playerID);
	// The zone hears a player leave: out of its team (after the zone script, whose component is made first)
	bool MsgPlayerExit(GameMessages::PlayerExit& msg);

	// The player's team in the zone control object's minigame, or 0 (also without one)
	static uint32_t GetZoneTeam(LWOOBJID playerID);

private:
	struct Team {
		std::set<LWOOBJID> players;
		int32_t color{};
	};

	Team* GetTeam(uint32_t teamID);
	const Team* GetTeam(uint32_t teamID) const;

	// The team a player put in team 0 gets (the client's choice, not counting the player itself), or 0
	uint32_t PickTeam(LWOOBJID playerID) const;

	// Sends an update to everyone (playerAddress unassigned) or to one player
	void SendUpdate(std::string data, const SystemAddress& playerAddress = UNASSIGNED_SYSTEM_ADDRESS) const;

	std::vector<Team> m_Teams;
	uint32_t m_PlayersPerTeam{};
};

#endif  //!__MINIGAMECONTROLCOMPONENT__H__
