#include "TeamContainer.h"

#include <ctime>

#include "ChatPackets.h"

#include "MessageType/Chat.h"
#include "MessageType/Game.h"

#include "ChatPacketHandler.h"
#include "PlayerContainer.h"

namespace {
	TeamContainer::Data g_TeamContainer{};
	// Starts from the time the chat server started (in millionths of a second), so a team's ID is not given out again
	// after a restart: the chat log tells teams apart by it
	LWOOBJID g_TeamIDCounter = static_cast<LWOOBJID>(std::time(nullptr)) * 1000000;

	// Routes a team game message to receiver's client through their world
	template<typename Msg>
	void SendTo(const PlayerData& receiver, Msg msg) {
		msg.target = receiver.playerID;
		ChatPacketHandler::SendRouted(receiver.playerID, receiver.worldServerSysAddr, msg);
	}

	// A zone as receiver's client is told it: clone 0 when it's the receiver's own clone
	LWOZONEID ZoneSeenBy(const PlayerData& receiver, const LWOZONEID& zoneID) {
		if (receiver.zoneID.GetCloneID() != zoneID.GetCloneID()) return zoneID;
		return LWOZONEID(zoneID.GetMapID(), zoneID.GetInstanceID(), 0);
	}
}

ChatHandoff TeamContainer::MakeHandoff() {
	ChatHandoff handoff;
	for (const auto* team : GetTeams()) {
		if (!team) continue;
		auto& carried = handoff.teams.emplace_back();
		carried.teamId = team->teamID;
		carried.leaderId = team->leaderID;
		carried.members = team->memberIDs;
		carried.lootFlag = team->lootFlag;
		carried.local = team->local;
		carried.zoneId = team->zoneId.GetMapID();
		carried.instanceId = team->zoneId.GetInstanceID();
		carried.cloneId = team->zoneId.GetCloneID();
	}
	return handoff;
}

void TeamContainer::Restore(const ChatHandoff& handoff) {
	for (const auto& carried : handoff.teams) {
		if (carried.members.empty()) continue;
		auto* team = new TeamData();
		team->teamID = carried.teamId;
		team->leaderID = carried.leaderId;
		team->memberIDs = carried.members;
		team->lootFlag = carried.lootFlag;
		team->local = carried.local;
		team->zoneId = LWOZONEID(carried.zoneId, carried.instanceId, carried.cloneId);
		GetTeamsMut().push_back(team);
		g_TeamIDCounter = std::max(g_TeamIDCounter, carried.teamId);
	}
	LOG("Took over %zu team(s) from the last chat server", handoff.teams.size());
}

const TeamContainer::Data& TeamContainer::GetTeamContainer() {
	return g_TeamContainer;
}

std::vector<TeamData*>& TeamContainer::GetTeamsMut() {
	return g_TeamContainer.mTeams;
}

const std::vector<TeamData*>& TeamContainer::GetTeams() {
	return GetTeamsMut();
}

void TeamContainer::Shutdown() {
	for (auto* team : g_TeamContainer.mTeams) if (team) delete team;
}

void TeamContainer::HandleTeamInvite(const ChatPackets::TeamInvite& invite, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = invite.playerID;
	const LUWString& invitedPlayer = invite.invitedPlayer;

	const auto& player = Game::playerContainer.GetPlayerData(playerID);

	if (!player) return;

	auto* team = GetTeam(playerID);

	if (team == nullptr) {
		team = CreateTeam(playerID);
	}

	const auto& other = Game::playerContainer.GetPlayerData(invitedPlayer.GetAsString());

	if (!other) return;

	if (GetTeam(other.playerID) != nullptr) {
		return;
	}

	if (team->memberIDs.size() > 3) {
		// no more teams greater than 4

		LOG("Someone tried to invite a 5th player to a team");
		return;
	}

	ChatPacketHandler::SendRouted(other.playerID, other.worldServerSysAddr, ClientPackets::TeamInvite(LUWString(player.playerName.c_str()), player.playerID));

	LOG("Got team invite: %llu -> %s", playerID, invitedPlayer.GetAsString().c_str());

	bool failed = false;
	for (const auto& ignore : other.ignoredPlayers) {
		if (ignore.playerId == player.playerID) {
			failed = true;
			break;
		}
	}

	ClientPackets::TeamInviteInitialResponse response{};
	response.inviteFailedToSend = failed;
	response.playerName = invitedPlayer.string;
	ChatPacketHandler::SendRouted(playerID, player.worldServerSysAddr, response, player.worldServerSysAddr == UNASSIGNED_SYSTEM_ADDRESS);
}

void TeamContainer::HandleTeamInviteResponse(const ChatPackets::TeamInviteResponse& response, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = response.playerID;
	const char declined = response.declined;
	const LWOOBJID leaderID = response.leaderID;

	LOG("Invite reponse received: %llu -> %llu (%d)", playerID, leaderID, declined);

	if (declined) {
		return;
	}

	auto* team = GetTeam(leaderID);

	if (team == nullptr) {
		LOG("Failed to find team for leader (%llu)", leaderID);

		team = GetTeam(playerID);
	}

	if (team == nullptr) {
		LOG("Failed to find team for player (%llu)", playerID);
		return;
	}

	AddMember(team, playerID);
}

void TeamContainer::HandleTeamLeave(const ChatPackets::TeamLeave& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;

	auto* team = GetTeam(playerID);

	LOG("(%llu) leaving team", playerID);

	if (team != nullptr) {
		RemoveMember(team, playerID, false, false, true);
	}
}

void TeamContainer::HandleTeamKick(const ChatPackets::TeamKick& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;
	const LUWString& kickedPlayer = request.kickedPlayer;


	LOG("(%llu) kicking (%s) from team", playerID, kickedPlayer.GetAsString().c_str());

	const auto& kicked = Game::playerContainer.GetPlayerData(kickedPlayer.GetAsString());

	LWOOBJID kickedId = LWOOBJID_EMPTY;

	if (kicked) {
		kickedId = kicked.playerID;
	} else {
		kickedId = Game::playerContainer.GetId(kickedPlayer.string);
	}

	if (kickedId == LWOOBJID_EMPTY) return;

	auto* team = GetTeam(playerID);

	if (team != nullptr) {
		if (team->leaderID != playerID || team->leaderID == kickedId) return;

		RemoveMember(team, kickedId, false, true, false);
	}
}

void TeamContainer::HandleTeamPromote(const ChatPackets::TeamSetLeader& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;
	const LUWString& promotedPlayer = request.promotedPlayer;

	LOG("(%llu) promoting (%s) to team leader", playerID, promotedPlayer.GetAsString().c_str());

	const auto& promoted = Game::playerContainer.GetPlayerData(promotedPlayer.GetAsString());

	if (!promoted) return;

	auto* team = GetTeam(playerID);

	if (team != nullptr) {
		if (team->leaderID != playerID) return;

		PromoteMember(team, promoted.playerID);
	}
}

void TeamContainer::HandleTeamLootOption(const ChatPackets::TeamSetLoot& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;
	const char option = request.lootFlag;

	auto* team = GetTeam(playerID);

	if (team != nullptr) {
		if (team->leaderID != playerID) return;

		team->lootFlag = option;

		TeamStatusUpdate(team);

		UpdateTeamsOnWorld(team, false);
	}
}

void TeamContainer::HandleTeamStatusRequest(const ChatPackets::TeamGetStatus& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;

	auto* team = GetTeam(playerID);
	const auto& data = Game::playerContainer.GetPlayerData(playerID);

	if (team != nullptr && data) {
		LOG_DEBUG("Player %llu is requesting team status", playerID);
		if (team->local && data.zoneID.GetMapID() != team->zoneId.GetMapID() && data.zoneID.GetCloneID() != team->zoneId.GetCloneID()) {
			RemoveMember(team, playerID, false, false, false, true);

			return;
		}

		if (team->memberIDs.size() <= 1 && !team->local) {
			DisbandTeam(team, LWOOBJID_EMPTY, u"");

			return;
		}

		if (!team->local) {
			SendTo(data, ClientPackets::TeamSetLeader(team->leaderID));
		} else {
			SendTo(data, ClientPackets::TeamSetLeader(LWOOBJID_EMPTY));
		}

		TeamStatusUpdate(team);

		const auto leaderName = GeneralUtils::UTF8ToUTF16(data.playerName);

		for (const auto memberId : team->memberIDs) {
			const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

			if (memberId == playerID) continue;

			const auto memberName = Game::playerContainer.GetName(memberId);

			if (otherMember) {
				SendTo(otherMember, ClientPackets::TeamSetOffWorldFlag(data.playerID, ZoneSeenBy(otherMember, data.zoneID)));
			}
			SendTo(data, ClientPackets::TeamAddPlayer(false, team->local, false, memberId, memberName, ZoneSeenBy(data, otherMember ? otherMember.zoneID : LWOZONEID(0, 0, 0))));
		}

		UpdateTeamsOnWorld(team, false);
	}
}

void TeamContainer::CreateTeamServer(const ChatPackets::CreateTeam& request, const SystemAddress& sysAddr) {
	// Requests for more than 4 players (ChatPackets::CreateTeam::MAX_MEMBERS) were dropped when read
	const std::vector<LWOOBJID>& members = request.members;
	const LWOZONEID zoneId = request.zoneID;

	auto* team = CreateLocalTeam(members);

	if (team != nullptr) {
		team->zoneId = zoneId;
		UpdateTeamsOnWorld(team, false);
	}
}

TeamData* TeamContainer::CreateLocalTeam(std::vector<LWOOBJID> members) {
	if (members.empty()) {
		return nullptr;
	}

	TeamData* newTeam = nullptr;

	for (const auto member : members) {
		auto* team = GetTeam(member);

		if (team != nullptr) {
			RemoveMember(team, member, false, false, true);
		}

		if (newTeam == nullptr) {
			newTeam = CreateTeam(member, true);
		} else {
			AddMember(newTeam, member);
		}
	}

	newTeam->lootFlag = 0;

	TeamStatusUpdate(newTeam);

	return newTeam;
}

TeamData* TeamContainer::CreateTeam(LWOOBJID leader, bool local) {
	auto* team = new TeamData();

	team->teamID = ++g_TeamIDCounter;
	team->leaderID = leader;
	team->local = local;

	GetTeamsMut().push_back(team);

	AddMember(team, leader);

	return team;
}

TeamData* TeamContainer::GetTeam(LWOOBJID playerID) {
	for (auto* team : GetTeams()) {
		if (std::find(team->memberIDs.begin(), team->memberIDs.end(), playerID) == team->memberIDs.end()) continue;

		return team;
	}

	return nullptr;
}

void TeamContainer::AddMember(TeamData* team, LWOOBJID playerID) {
	if (team->memberIDs.size() >= 4) {
		LOG("Tried to add player to team that already had 4 players");
		const auto& player = Game::playerContainer.GetPlayerData(playerID);
		if (!player) return;
		ChatPackets::Client::SystemMessage(u"The teams is full! You have not been added to a team!").Send(player.worldServerSysAddr);
		return;
	}

	const auto index = std::find(team->memberIDs.begin(), team->memberIDs.end(), playerID);

	if (index != team->memberIDs.end()) return;

	team->memberIDs.push_back(playerID);

	const auto& leader = Game::playerContainer.GetPlayerData(team->leaderID);
	const auto& member = Game::playerContainer.GetPlayerData(playerID);

	if (!leader || !member) return;

	const auto leaderName = GeneralUtils::UTF8ToUTF16(leader.playerName);
	const auto memberName = GeneralUtils::UTF8ToUTF16(member.playerName);

	SendTo(member, ClientPackets::TeamInviteConfirm(false, leader.playerID, leader.zoneID, team->lootFlag, 0, 0, leaderName));

	if (!team->local) {
		SendTo(member, ClientPackets::TeamSetLeader(leader.playerID));
	} else {
		SendTo(member, ClientPackets::TeamSetLeader(LWOOBJID_EMPTY));
	}

	UpdateTeamsOnWorld(team, false);

	for (const auto memberId : team->memberIDs) {
		const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

		if (otherMember == member) continue;

		const auto otherMemberName = Game::playerContainer.GetName(memberId);

		SendTo(member, ClientPackets::TeamAddPlayer(false, team->local, false, memberId, otherMemberName, ZoneSeenBy(member, otherMember ? otherMember.zoneID : LWOZONEID(0, 0, 0))));

		if (otherMember) {
			SendTo(otherMember, ClientPackets::TeamAddPlayer(false, team->local, false, member.playerID, memberName, ZoneSeenBy(otherMember, member.zoneID)));
		}
	}
}

void TeamContainer::RemoveMember(TeamData* team, LWOOBJID causingPlayerID, bool disband, bool kicked, bool leaving, bool silent) {
	LOG_DEBUG("Player %llu is leaving team %i", causingPlayerID, team->teamID);
	const auto index = std::ranges::find(team->memberIDs, causingPlayerID);

	if (index == team->memberIDs.end()) return;

	team->memberIDs.erase(index);

	const auto& member = Game::playerContainer.GetPlayerData(causingPlayerID);

	const auto causingMemberName = Game::playerContainer.GetName(causingPlayerID);

	if (member && !silent) {
		SendTo(member, ClientPackets::TeamRemovePlayer(disband, kicked, leaving, team->local, LWOOBJID_EMPTY, causingPlayerID, causingMemberName));
	}

	if (team->memberIDs.size() <= 1) {
		DisbandTeam(team, causingPlayerID, causingMemberName);
	} else /* team has enough members to be a team still */ {
		team->leaderID = (causingPlayerID == team->leaderID) ? team->memberIDs[0] : team->leaderID;
		for (const auto memberId : team->memberIDs) {
			if (silent && memberId == causingPlayerID) {
				continue;
			}

			const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

			if (!otherMember) continue;

			SendTo(otherMember, ClientPackets::TeamRemovePlayer(disband, kicked, leaving, team->local, team->leaderID, causingPlayerID, causingMemberName));
		}

		UpdateTeamsOnWorld(team, false);
	}
}

void TeamContainer::PromoteMember(TeamData* team, LWOOBJID newLeader) {
	team->leaderID = newLeader;

	for (const auto memberId : team->memberIDs) {
		const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

		if (!otherMember) continue;

		SendTo(otherMember, ClientPackets::TeamSetLeader(newLeader));
	}

	// The worlds' copies have the new leader too
	UpdateTeamsOnWorld(team, false);
}

void TeamContainer::HandleActivityWorldEntered(const ChatPackets::ActivityWorldEntered& entered, const SystemAddress& sysAddr) {
	auto* team = GetTeam(entered.playerID);
	if (!team || team->local) return;

	LOG("(%llu) went into an activity world, disbanding their team", entered.playerID);
	DisbandTeam(team, entered.playerID, Game::playerContainer.GetName(entered.playerID), false);
}

void TeamContainer::DisbandTeam(TeamData* team, const LWOOBJID causingPlayerID, const std::u16string& causingPlayerName, const bool withLeader) {
	const auto index = std::ranges::find(GetTeams(), team);

	if (index == GetTeams().end()) return;
	LOG_DEBUG("Disbanding team %i", (*index)->teamID);

	for (const auto memberId : team->memberIDs) {
		const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

		if (!otherMember) continue;

		if (withLeader) SendTo(otherMember, ClientPackets::TeamSetLeader(LWOOBJID_EMPTY));
		SendTo(otherMember, ClientPackets::TeamRemovePlayer(true, false, false, team->local, withLeader ? team->leaderID : LWOOBJID_EMPTY, causingPlayerID, causingPlayerName));
	}

	UpdateTeamsOnWorld(team, true);

	GetTeamsMut().erase(index);

	delete team;
}

void TeamContainer::TeamStatusUpdate(TeamData* team) {
	const auto index = std::find(GetTeams().begin(), GetTeams().end(), team);

	if (index == GetTeams().end()) return;

	const auto& leader = Game::playerContainer.GetPlayerData(team->leaderID);

	if (!leader) return;

	const auto leaderName = GeneralUtils::UTF8ToUTF16(leader.playerName);

	for (const auto memberId : team->memberIDs) {
		const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);

		if (!otherMember) continue;

		if (!team->local) {
			SendTo(otherMember, ClientPackets::TeamGetStatusResponse(team->leaderID, leader.zoneID, team->lootFlag, 0, leaderName));
		}
	}

	UpdateTeamsOnWorld(team, false);
}

void TeamContainer::UpdateTeamsOnWorld(TeamData* team, bool deleteTeam) {
	ChatPackets::TeamUpdate update;
	update.teamID = team->teamID;
	update.deleteTeam = deleteTeam;

	if (!deleteTeam) {
		update.lootFlag = team->lootFlag;
		update.members = team->memberIDs;
		update.leaderID = team->leaderID;
		update.local = team->local;
		// Each member's world, as the clients' off-world flags have it (an offline member: none)
		for (const auto memberID : team->memberIDs) {
			const auto& member = Game::playerContainer.GetPlayerData(memberID);
			update.memberZones.push_back(member ? member.zoneID : LWOZONEID(0, 0, 0));
		}
	}

	update.Broadcast();
}
