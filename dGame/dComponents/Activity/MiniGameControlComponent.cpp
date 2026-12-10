#include "MiniGameControlComponent.h"

#include "ActivityMessages.h"
#include "Entity.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "Game.h"

#include <limits>

void MiniGameControlComponent::SetParameters(const uint32_t numTeams, const uint32_t playersPerTeam) {
	m_Teams.assign(numTeams, Team{});
	m_PlayersPerTeam = playersPerTeam;
	SendUpdate(GameMessages::MiniGameUpdateClient::Parameters(numTeams, playersPerTeam));
}

MiniGameControlComponent::Team* MiniGameControlComponent::GetTeam(const uint32_t teamID) {
	return teamID > 0 && teamID <= m_Teams.size() ? &m_Teams[teamID - 1] : nullptr;
}

const MiniGameControlComponent::Team* MiniGameControlComponent::GetTeam(const uint32_t teamID) const {
	return teamID > 0 && teamID <= m_Teams.size() ? &m_Teams[teamID - 1] : nullptr;
}

uint32_t MiniGameControlComponent::PickTeam(const LWOOBJID playerID) const {
	// The first empty team at once, else the first with the fewest players that has room
	uint32_t fewestPlayers = std::numeric_limits<uint32_t>::max();
	uint32_t picked = 0;
	for (uint32_t i = 0; i < m_Teams.size(); i++) {
		const auto& players = m_Teams[i].players;
		const auto count = static_cast<uint32_t>(players.size() - players.count(playerID));
		if (count == 0) return i + 1;
		if (count < fewestPlayers && count < m_PlayersPerTeam) {
			fewestPlayers = count;
			picked = i + 1;
		}
	}
	return picked;
}

uint32_t MiniGameControlComponent::SetPlayerTeam(const LWOOBJID playerID, uint32_t teamID) {
	if (teamID == 0) teamID = PickTeam(playerID);
	auto* const team = GetTeam(teamID);
	if (!team) return 0;

	const auto current = GetPlayerTeam(playerID);
	const auto players = static_cast<uint32_t>(team->players.size() - team->players.count(playerID));
	if (players >= m_PlayersPerTeam) return 0;
	if (current == teamID) return teamID;

	// A move goes out as the player leaving, then joining: the client moves a player in one update only while it still
	// has the player's activity data, which a new activity serialization of the zone control object clears
	if (current != 0) {
		GetTeam(current)->players.erase(playerID);
		SendUpdate(GameMessages::MiniGameUpdateClient::RemovePlayer(playerID));
	}
	team->players.insert(playerID);
	SendUpdate(GameMessages::MiniGameUpdateClient::PlayerTeam(playerID, teamID));
	return teamID;
}

bool MiniGameControlComponent::RemovePlayer(const LWOOBJID playerID) {
	for (auto& team : m_Teams) {
		if (team.players.erase(playerID) != 0) {
			SendUpdate(GameMessages::MiniGameUpdateClient::RemovePlayer(playerID));
			return true;
		}
	}
	return false;
}

uint32_t MiniGameControlComponent::GetPlayerTeam(const LWOOBJID playerID) const {
	for (uint32_t i = 0; i < m_Teams.size(); i++) {
		if (m_Teams[i].players.contains(playerID)) return i + 1;
	}
	return 0;
}

std::vector<LWOOBJID> MiniGameControlComponent::GetTeamPlayers(const uint32_t teamID) const {
	const auto* const team = GetTeam(teamID);
	if (!team) return {};
	return { team->players.begin(), team->players.end() };
}

void MiniGameControlComponent::SetTeamColor(const uint32_t teamID, const int32_t color) {
	auto* const team = GetTeam(teamID);
	if (!team) return;
	team->color = color;
	SendUpdate(GameMessages::MiniGameUpdateClient::TeamColor(teamID, color));
}

int32_t MiniGameControlComponent::GetTeamColor(const uint32_t teamID) const {
	const auto* const team = GetTeam(teamID);
	return team ? team->color : 0;
}

void MiniGameControlComponent::OnPlayerLoaded(const SystemAddress& address) const {
	// Nothing to tell before there are teams: the client starts without any
	if (m_Teams.empty() || address == UNASSIGNED_SYSTEM_ADDRESS) return;
	SendUpdate(GameMessages::MiniGameUpdateClient::Parameters(GetNumTeams(), m_PlayersPerTeam), address);
	for (uint32_t teamID = 1; teamID <= m_Teams.size(); teamID++) {
		const auto& team = m_Teams[teamID - 1];
		if (team.color != 0) SendUpdate(GameMessages::MiniGameUpdateClient::TeamColor(teamID, team.color), address);
		for (const auto playerID : team.players) {
			SendUpdate(GameMessages::MiniGameUpdateClient::PlayerTeam(playerID, teamID), address);
		}
	}
}

MiniGameControlComponent::MiniGameControlComponent(Entity* parent, const int32_t componentID) : ActivityComponent(parent, componentID) {
	RegisterMsg(&MiniGameControlComponent::MsgPlayerExit);
}

bool MiniGameControlComponent::MsgPlayerExit(GameMessages::PlayerExit& msg) {
	if (msg.player) OnPlayerRemoved(msg.player->GetObjectID());
	return false;
}

void MiniGameControlComponent::OnPlayerRemoved(const LWOOBJID playerID) {
	RemovePlayer(playerID);
}

uint32_t MiniGameControlComponent::GetZoneTeam(const LWOOBJID playerID) {
	if (!Game::entityManager) return 0;
	const auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (!zoneControl) return 0;
	const auto* const minigame = zoneControl->GetComponent<MiniGameControlComponent>();
	return minigame ? minigame->GetPlayerTeam(playerID) : 0;
}

void MiniGameControlComponent::SendUpdate(std::string data, const SystemAddress& playerAddress) const {
	GameMessages::MiniGameUpdateClient update;
	update.target = m_Parent->GetObjectID();
	update.data = std::move(data);
	if (playerAddress == UNASSIGNED_SYSTEM_ADDRESS) update.Send(UNASSIGNED_SYSTEM_ADDRESS);
	else update.SendToClient(playerAddress);
}
