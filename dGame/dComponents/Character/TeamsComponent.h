#ifndef TEAMSCOMPONENT_H
#define TEAMSCOMPONENT_H

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

#include <cstdint>
#include <vector>

struct CDActivities;

namespace GameMessages {
	struct TeamGetSize;
	struct TeamIsOnWorldMember;
	struct TeamNotifyUpdateMissionTask;
}

/**
 * The player's team (92), as the client's: only a player has one (made with the player's own components, not from the
 * registry), and it holds that player's copy of the team. The chat server owns the team across worlds; a world keeps
 * no team table, only these copies, which the chat server's team updates set for every member in the world. Everything
 * in the world that asks about a team asks a member's copy. Nothing of it is sent in a construction.
 */
class TeamsComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::TEAMS;

	// A copy of the team a teammate in the world has that lists the player, if any (a player made after the update)
	TeamsComponent(Entity* parent, const int32_t componentID);

	/**
	 * The chat server's update of a team (TEAM_GET_STATUS): every listed member in this world gets the copy; a player
	 * whose copy it was and who is no longer listed leaves it. Fewer than two members make no new team; a team that
	 * is down to fewer than two takes everyone's copies of team buffs, as does leaving it. memberZones is where each
	 * member is, in members' order (all 0: offline); without them a member is in this world when their player is.
	 */
	static void OnTeamUpdate(LWOOBJID teamID, uint8_t lootOption, const std::vector<LWOOBJID>& members,
		LWOOBJID leaderID = LWOOBJID_EMPTY, bool local = false, const std::vector<LWOZONEID>& memberZones = {});

	// The chat server deleted the team: everyone in the world leaves it and loses their copies of team buffs
	static void OnTeamDeleted(LWOOBJID teamID);

	// The team ID of a world's local team (the chat server's teams have IDs far above it)
	static constexpr LWOOBJID LOCAL_TEAM_ID = 1;

	// Whether an activity is played by teams of two or more players (its Activities row: a team or more, a team of two
	// or more). Survival, the spider queen, the Battle of Nimbus Station, the dragon and Frakjaw are (one team), so is a
	// game of two such teams against each other (the Castle Defense prototype, Siege); races (several teams of one),
	// the shooting gallery and other single player activities are not
	static bool IsLocalTeamActivity(const CDActivities& activity);

	// How many local teams the world's players are split into: the most teams of its activities that are played by
	// teams (1 for a world of one team)
	static uint32_t LocalTeamCount();

	// Whether the players in this world are on its local team: an activity of this world is one team of two or more
	// players, as live (the worlds it sent local teams in are exactly these)
	static bool IsLocalTeamWorld();

	/**
	 * The player loaded into the world. In a local team world, as live: SetLocalTeam to them, then with others here
	 * TeamCreateLocal (everyone, in the order they came, the player last) to them, and to a lone player already here;
	 * a team already formed gets TeamAddPlayer (local, the activity's noTeamLootOnDeath, no zone) for them instead.
	 * In a world of two or more local teams each is its own team: the player joins the one with the fewest players (the
	 * first of those), only its members hear of it, and the team IDs follow LOCAL_TEAM_ID one per team.
	 * Then the zone control object hears PlayerAddedToLocalTeam with the team (from 0).
	 * The chat server is told first (ActivityWorldEntered): the player's invite team disbands, as live.
	 */
	void OnPlayerLoaded();

	/**
	 * The player leaves the world's local team (leaving the world): every member left is sent TeamRemovePlayer (local,
	 * no leader) for them, and so are they when tellPlayer (they asked to go). Nothing for a player on no local team.
	 */
	void LeaveLocalTeam(bool tellPlayer);

	// The player leaves the world: off the local team, the others are told (the client's PreShutdown disbands its copy)
	void Preshutdown() override;

	// The team of an object, if it is a player on a team (nullptr otherwise)
	static TeamsComponent* GetTeam(const Entity* player);
	static TeamsComponent* GetTeam(LWOOBJID player);

	bool IsOnTeam() const { return m_TeamID != LWOOBJID_EMPTY; }

	LWOOBJID GetTeamID() const { return m_TeamID; }

	// Every member, in this world or not, as the chat server listed them
	const std::vector<LWOOBJID>& GetMembers() const { return m_Members; }

	bool IsMember(LWOOBJID player) const;

	// 0: round robin, 1: free for all
	uint8_t GetLootOption() const { return m_LootOption; }

	// The team's leader (LWOOBJID_EMPTY: none, as a local team has)
	LWOOBJID GetLeaderID() const { return m_LeaderID; }

	bool IsLeader(LWOOBJID player) const { return m_LeaderID != LWOOBJID_EMPTY && m_LeaderID == player; }

	// A local team: the players of an activity in its world, not a team made by invites
	bool IsLocal() const { return m_IsLocal; }

	// Which of the world's local teams the player is on (from 0); 0 when not on one
	uint32_t GetLocalTeamIndex() const { return m_LocalTeamIndex; }

	// Whether a member who is dead shares no loot
	bool GetNoLootOnDeath() const { return m_NoLootOnDeath; }

	// Where a member is, as the chat server last said (LWOZONEID(0, 0, 0): offline or not known)
	LWOZONEID GetMemberZone(LWOOBJID player) const;

	// Whether a member is in this world (the client's off-world flag cleared): their zone is this world's
	bool IsOnWorldMember(LWOOBJID player) const;

	// The members in this world, in the team's order (the client's TeamGetOnWorldMembers)
	std::vector<LWOOBJID> GetOnWorldMembers() const;

	// How many members there are, or only those in this world (the client's TeamGetSize)
	uint32_t GetSize(bool onWorldOnly) const;

	bool MsgTeamGetSize(GameMessages::TeamGetSize& msg);
	bool MsgTeamIsOnWorldMember(GameMessages::TeamIsOnWorldMember& msg);
	// Every member in this world but originalUpdatee gets the update as an UpdateMissionTask from the team
	bool MsgTeamNotifyUpdateMissionTask(GameMessages::TeamNotifyUpdateMissionTask& msg);

	/**
	 * The members who share this player's loot, as the client's TeamGetLootMembers: the members in this world, a member
	 * other than the player only within the world's team radius of the player (a radius below 0: every one of them), and
	 * with noLootOnDeath no dead member (the player neither). In the team's order.
	 */
	std::vector<LWOOBJID> GetLootMembers(bool noLootOnDeath) const;

	// The client's team radius when the world's ZoneTable teamRadius is 0
	static constexpr float DEFAULT_TEAM_RADIUS = 250.0f;

	// A world's team radius: its ZoneTable teamRadius, or DEFAULT_TEAM_RADIUS when that is 0
	static float GetTeamRadius(uint32_t mapID);

	/**
	 * Round robin: the member whose turn it is for the next item (the member after the last one). The turn is the
	 * team's: it moves on for every member's copy in the world, whoever's loot it is (live).
	 */
	LWOOBJID GetNextLootOwner();

private:
	// The TeamsComponent of a player in the world, on a team or not
	static TeamsComponent* GetTeamsComponentOf(LWOOBJID player);

	void SetTeam(LWOOBJID teamID, uint8_t lootOption, const std::vector<LWOOBJID>& members, uint32_t lootRound);

	void LeaveTeam();

	// This copy becomes the world's local team with these members (on a team once there are two)
	void SetLocalTeam(const std::vector<LWOOBJID>& members, bool noLootOnDeath, uint32_t lootRound, uint32_t teamIndex);

	// The members' copies of this team in the world, this one too
	std::vector<TeamsComponent*> CopiesInWorld() const;

	LWOOBJID m_TeamID = LWOOBJID_EMPTY;
	uint8_t m_LootOption = 0;
	std::vector<LWOOBJID> m_Members{};
	LWOOBJID m_LeaderID = LWOOBJID_EMPTY;
	bool m_IsLocal = false;
	uint32_t m_LocalTeamIndex = 0;
	bool m_NoLootOnDeath = false;
	// Where each member is, in m_Members' order; empty when the update gave none
	std::vector<LWOZONEID> m_MemberZones{};
	// The member who had the last round robin item, by index in m_Members
	uint32_t m_LootRound = 0;
};

#endif // TEAMSCOMPONENT_H
