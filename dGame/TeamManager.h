#pragma once

#include "Entity.h"

struct Team {
	Team();

	LWOOBJID GetNextLootOwner();
	LWOOBJID teamID = LWOOBJID_EMPTY;
	char lootOption = 0;
	std::vector<LWOOBJID> members{};
	char lootRound = 0;
};

class TeamManager {
public:
	static TeamManager* Instance() {
		if (!m_Address) {
			m_Address = new TeamManager();
		}

		return m_Address;
	}

	Team* GetTeam(LWOOBJID member) const;
	LWOOBJID GetNextLootOwner(Team* team) const;
	void UpdateTeam(LWOOBJID teamId, char lootOption, const std::vector<LWOOBJID>& members);
	void DeleteTeam(LWOOBJID teamId);

	explicit TeamManager();
	~TeamManager();

private:
	// Sends RemoveTeamBuffs to each of members in this world who is not in remaining
	static void RemoveTeamBuffs(const std::vector<LWOOBJID>& members, const std::vector<LWOOBJID>& remaining);

	static TeamManager* m_Address; //For singleton method
	std::unordered_map<LWOOBJID, Team*> m_Teams{};
};

