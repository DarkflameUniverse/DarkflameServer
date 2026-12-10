#include "TeamsComponent.h"

#include "CDZoneTableTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "dZoneManager.h"

#include <algorithm>

namespace {
	// Every player copy of the team in the world
	std::vector<TeamsComponent*> HoldersOf(const LWOOBJID teamID) {
		std::vector<TeamsComponent*> holders;
		for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::TEAMS)) {
			auto* const teams = entity->GetComponent<TeamsComponent>();
			if (teams && teams->GetTeamID() == teamID) holders.push_back(teams);
		}
		return holders;
	}

	// Sends RemoveTeamBuffs to each of members in this world who is not in remaining
	void RemoveTeamBuffs(const std::vector<LWOOBJID>& members, const std::vector<LWOOBJID>& remaining) {
		for (const auto member : members) {
			if (std::ranges::find(remaining, member) != remaining.end()) continue;
			GameMessages::RemoveTeamBuffs removeTeamBuffs;
			removeTeamBuffs.target = member;
			if (auto* const entity = Game::entityManager->GetEntity(member)) entity->HandleMsg(removeTeamBuffs);
		}
	}
}

TeamsComponent::TeamsComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	const auto playerID = m_Parent->GetObjectID();
	for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::TEAMS)) {
		const auto* const teammate = entity->GetComponent<TeamsComponent>();
		if (!teammate || teammate == this || !teammate->IsOnTeam() || !teammate->IsMember(playerID)) continue;
		SetTeam(teammate->m_TeamID, teammate->m_LootOption, teammate->m_Members, teammate->m_LootRound);
		return;
	}
}

void TeamsComponent::OnTeamUpdate(const LWOOBJID teamID, const uint8_t lootOption, const std::vector<LWOOBJID>& members) {
	const auto holders = HoldersOf(teamID);
	if (holders.empty() && members.size() <= 1) return;

	const auto previous = holders.empty() ? std::vector<LWOOBJID>{} : holders.front()->m_Members;
	const auto lootRound = holders.empty() ? 0u : holders.front()->m_LootRound;

	// As the client: a player who left, and everyone when fewer than two are left, loses their copies of team buffs
	RemoveTeamBuffs(previous, members.size() < 2 ? std::vector<LWOOBJID>{} : members);

	for (auto* const holder : holders) {
		if (std::ranges::find(members, holder->m_Parent->GetObjectID()) == members.end()) holder->LeaveTeam();
	}

	for (const auto member : members) {
		auto* const teams = GetTeamsComponentOf(member);
		if (teams) teams->SetTeam(teamID, lootOption, members, lootRound);
	}
}

void TeamsComponent::OnTeamDeleted(const LWOOBJID teamID) {
	const auto holders = HoldersOf(teamID);
	if (holders.empty()) return;

	// The team broke up: everyone in it loses their copies of team buffs, as on the client
	RemoveTeamBuffs(holders.front()->m_Members, {});

	for (auto* const holder : holders) holder->LeaveTeam();
}

TeamsComponent* TeamsComponent::GetTeamsComponentOf(const LWOOBJID player) {
	auto* const entity = Game::entityManager->GetEntity(player);
	return entity ? entity->GetComponent<TeamsComponent>() : nullptr;
}

TeamsComponent* TeamsComponent::GetTeam(const Entity* player) {
	auto* const teams = player ? player->GetComponent<TeamsComponent>() : nullptr;
	return teams && teams->IsOnTeam() ? teams : nullptr;
}

TeamsComponent* TeamsComponent::GetTeam(const LWOOBJID player) {
	return GetTeam(Game::entityManager->GetEntity(player));
}

bool TeamsComponent::IsMember(const LWOOBJID player) const {
	return std::ranges::find(m_Members, player) != m_Members.end();
}

std::vector<LWOOBJID> TeamsComponent::GetLootMembers(const bool noLootOnDeath) const {
	std::vector<LWOOBJID> lootMembers;
	const auto radius = GetTeamRadius(Game::zoneManager->GetZoneID().GetMapID());
	const auto playerID = m_Parent->GetObjectID();
	const auto position = m_Parent->GetPosition();
	for (const auto member : m_Members) {
		const auto* const entity = member == playerID ? m_Parent : Game::entityManager->GetEntity(member);
		// Not in this world
		if (!entity) continue;
		if (radius >= 0.0f && member != playerID && NiPoint3::DistanceSquared(position, entity->GetPosition()) > radius * radius) continue;
		if (noLootOnDeath) {
			GameMessages::IsDead isDead;
			if (isDead.Send(member) && isDead.bDead) continue;
		}
		lootMembers.push_back(member);
	}
	return lootMembers;
}

float TeamsComponent::GetTeamRadius(const uint32_t mapID) {
	const auto* const zone = CDZoneTableTable::Query(mapID);
	return zone && zone->teamRadius != 0.0f ? zone->teamRadius : DEFAULT_TEAM_RADIUS;
}

LWOOBJID TeamsComponent::GetNextLootOwner() {
	m_LootRound++;
	if (m_LootRound >= m_Members.size()) m_LootRound = 0;

	for (auto* const copy : CopiesInWorld()) copy->m_LootRound = m_LootRound;

	return m_Members[m_LootRound];
}

void TeamsComponent::SetTeam(const LWOOBJID teamID, const uint8_t lootOption, const std::vector<LWOOBJID>& members, const uint32_t lootRound) {
	m_TeamID = teamID;
	m_LootOption = lootOption;
	m_Members = members;
	m_LootRound = lootRound;
}

void TeamsComponent::LeaveTeam() {
	m_TeamID = LWOOBJID_EMPTY;
	m_LootOption = 0;
	m_Members.clear();
	m_LootRound = 0;
}

std::vector<TeamsComponent*> TeamsComponent::CopiesInWorld() const {
	std::vector<TeamsComponent*> copies;
	for (const auto member : m_Members) {
		auto* const teams = GetTeamsComponentOf(member);
		if (teams && teams->m_TeamID == m_TeamID) copies.push_back(teams);
	}
	return copies;
}
