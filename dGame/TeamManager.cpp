#include "TeamManager.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "dConfig.h"
#include "GameMessages.h"

#include <algorithm>

TeamManager* TeamManager::m_Address = nullptr; //For singleton method

Team::Team() {
	lootOption = Game::config->GetValue("default_team_loot") == "0" ? 0 : 1;
}

LWOOBJID Team::GetNextLootOwner() {
	lootRound++;

	if (lootRound >= members.size()) {
		lootRound = 0;
	}

	return members[lootRound];
}

TeamManager::TeamManager() {
}

Team* TeamManager::GetTeam(LWOOBJID member) const {
	for (const auto& pair : m_Teams) {
		for (const auto memberId : pair.second->members) {
			if (memberId == member) {
				return pair.second;
			}
		}
	}

	return nullptr;
}

LWOOBJID TeamManager::GetNextLootOwner(Team* team) const {
	team->lootRound++;

	if (team->lootRound >= team->members.size()) {
		team->lootRound = 0;
	}

	return team->members[team->lootRound];
}

void TeamManager::RemoveTeamBuffs(const std::vector<LWOOBJID>& members, const std::vector<LWOOBJID>& remaining) {
	for (const auto member : members) {
		if (std::ranges::find(remaining, member) != remaining.end()) continue;
		GameMessages::RemoveTeamBuffs removeTeamBuffs;
		removeTeamBuffs.target = member;
		if (auto* const entity = Game::entityManager->GetEntity(member)) entity->HandleMsg(removeTeamBuffs);
	}
}

void TeamManager::UpdateTeam(LWOOBJID teamId, char lootOption, const std::vector<LWOOBJID>& members) {
	const auto& pair = m_Teams.find(teamId);

	Team* team;

	if (pair == m_Teams.end()) {
		if (members.size() <= 1) {
			return;
		}

		team = new Team();
		m_Teams[teamId] = team;
	} else {
		team = pair->second;
	}

	// As the client: a player who left, and everyone when fewer than two are left, loses their copies of team buffs
	RemoveTeamBuffs(team->members, members.size() < 2 ? std::vector<LWOOBJID>{} : members);

	team->members = members;
	team->lootOption = lootOption;
}

void TeamManager::DeleteTeam(LWOOBJID teamId) {
	const auto& pair = m_Teams.find(teamId);

	if (pair == m_Teams.end()) return;

	// The team broke up: everyone in it loses their copies of team buffs, as on the client
	RemoveTeamBuffs(pair->second->members, {});

	delete pair->second;

	m_Teams.erase(teamId);
}

TeamManager::~TeamManager() {
}
