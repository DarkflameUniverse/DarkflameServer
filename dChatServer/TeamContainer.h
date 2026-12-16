// Darkflame Universe
// Copyright 2025

#ifndef TEAMCONTAINER_H
#define TEAMCONTAINER_H

#include <cstdint>
#include <string>
#include <vector>

#include "dCommonVars.h"
#include "ChatPackets.h"
#include "master/LiveUpdate.h"

struct SystemAddress;
struct PlayerData;
struct TeamData;

namespace TeamContainer {
	struct Data {
		std::vector<TeamData*> mTeams;
	};

	void Shutdown();

	void HandleTeamInvite(const ChatPackets::TeamInvite& invite, const SystemAddress& sysAddr);
	void HandleTeamInviteResponse(const ChatPackets::TeamInviteResponse& response, const SystemAddress& sysAddr);
	void HandleTeamLeave(const ChatPackets::TeamLeave& request, const SystemAddress& sysAddr);
	void HandleTeamKick(const ChatPackets::TeamKick& request, const SystemAddress& sysAddr);
	void HandleTeamPromote(const ChatPackets::TeamSetLeader& request, const SystemAddress& sysAddr);
	void HandleTeamLootOption(const ChatPackets::TeamSetLoot& request, const SystemAddress& sysAddr);
	void HandleTeamStatusRequest(const ChatPackets::TeamGetStatus& request, const SystemAddress& sysAddr);

	// A player loaded into an activity world (sent by that world): their invite team disbands, as live: each member is
	// sent TeamRemovePlayer (disband only, no leader, the player as the cause), no TeamSetLeader. A local team stays.
	void HandleActivityWorldEntered(const ChatPackets::ActivityWorldEntered& entered, const SystemAddress& sysAddr);

	void CreateTeamServer(const ChatPackets::CreateTeam& request, const SystemAddress& sysAddr);

	TeamData* CreateLocalTeam(std::vector<LWOOBJID> members);
	TeamData* CreateTeam(LWOOBJID leader, bool local = false);
	TeamData* GetTeam(LWOOBJID playerID);
	void AddMember(TeamData* team, LWOOBJID playerID);
	void RemoveMember(TeamData* team, LWOOBJID playerID, bool disband, bool kicked, bool leaving, bool silent = false);
	void PromoteMember(TeamData* team, LWOOBJID newLeader);
	// withLeader: the members are first sent TeamSetLeader (nobody) and the disband names the team's leader; without it
	// they are sent only the disband, naming no leader (a player went into an activity world)
	void DisbandTeam(TeamData* team, const LWOOBJID causingPlayerID, const std::u16string& causingPlayerName, bool withLeader = true);
	void TeamStatusUpdate(TeamData* team);
	void UpdateTeamsOnWorld(TeamData* team, bool deleteTeam);

	const TeamContainer::Data& GetTeamContainer();

	// Live updates: the teams, for the next chat server (CHAT_HANDOFF)
	ChatHandoff MakeHandoff();

	// Live updates: the teams the last chat server had. Nothing is sent to anyone: the clients and worlds still know
	// their teams; the players themselves come back as the worlds send them again.
	void Restore(const ChatHandoff& handoff);
	std::vector<TeamData*>& GetTeamsMut();
	const std::vector<TeamData*>& GetTeams();
};

#endif //!TEAMCONTAINER_H
