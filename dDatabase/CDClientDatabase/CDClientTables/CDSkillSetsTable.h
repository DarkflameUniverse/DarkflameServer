#pragma once

#include "CDTable.h"

#include <array>
#include <cstdint>
#include <map>

// A skill set (a SkillSets row): the skills a possessed object puts on its possessor's action bar, slot1 to slot4
// (0: none), and its priority over other sets in use (the highest wins)
struct CDSkillSet {
	std::array<int32_t, 4> slots{};
	float priority{};
};

// SkillSets, by id. A CDClient without the table has no sets.
class CDSkillSetsTable : public CDTable<CDSkillSetsTable, std::map<int32_t, CDSkillSet>> {
public:
	void LoadValuesFromDatabase();
	// The set, or nullptr
	const CDSkillSet* Get(int32_t id) const;
};

// A projectile launcher's skill load out: ProjectileLauncherComponent's skillLoadOutID, the SkillLoadOut row's
// loadLevel1 to loadLevel5 (SkillLoadLevels ids) and each SkillLoadLevels row's skillSetID.
class CDProjectileLauncherComponentTable : public CDTable<CDProjectileLauncherComponentTable, std::map<int32_t, std::array<int32_t, 5>>> {
public:
	static constexpr int32_t MAX_LOAD_LEVEL = 5;

	void LoadValuesFromDatabase();
	// The skill set of a launcher component's load level (1 to 5), or 0 when it has none
	int32_t GetSkillSetID(int32_t componentID, int32_t loadLevel) const;
};
