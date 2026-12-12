#include "CDSkillSetsTable.h"

namespace {
	// Whether the CDClient has the table
	bool HasTable(const char* const name) {
		auto query = CDClientDatabase::CreatePreppedStmt("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?;");
		query.bind(1, name);
		auto result = query.execQuery();
		return !result.eof();
	}
}

void CDSkillSetsTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	entries.clear();
	if (!HasTable("SkillSets")) return;

	auto rows = CDClientDatabase::ExecuteQuery("SELECT id, slot1, slot2, slot3, slot4, priority FROM SkillSets");
	while (!rows.eof()) {
		CDSkillSet set;
		set.slots = { rows.getIntField("slot1", 0), rows.getIntField("slot2", 0), rows.getIntField("slot3", 0), rows.getIntField("slot4", 0) };
		set.priority = static_cast<float>(rows.getFloatField("priority", 0.0));
		entries.insert_or_assign(rows.getIntField("id", 0), set);
		rows.nextRow();
	}
	rows.finalize();
}

const CDSkillSet* CDSkillSetsTable::Get(const int32_t id) const {
	const auto& entries = GetEntries();
	const auto it = entries.find(id);
	return it != entries.end() ? &it->second : nullptr;
}

void CDProjectileLauncherComponentTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	entries.clear();
	if (!HasTable("ProjectileLauncherComponent") || !HasTable("SkillLoadOut") || !HasTable("SkillLoadLevels")) return;

	// SkillLoadLevels: id -> skillSetID
	std::map<int32_t, int32_t> levelSets;
	auto levels = CDClientDatabase::ExecuteQuery("SELECT id, skillSetID FROM SkillLoadLevels");
	while (!levels.eof()) {
		levelSets.insert_or_assign(levels.getIntField("id", 0), levels.getIntField("skillSetID", 0));
		levels.nextRow();
	}
	levels.finalize();

	// SkillLoadOut: id -> the five levels' skill sets
	std::map<int32_t, std::array<int32_t, MAX_LOAD_LEVEL>> loadOuts;
	auto outs = CDClientDatabase::ExecuteQuery("SELECT id, loadLevel1, loadLevel2, loadLevel3, loadLevel4, loadLevel5 FROM SkillLoadOut");
	while (!outs.eof()) {
		std::array<int32_t, MAX_LOAD_LEVEL> sets{};
		for (int32_t i = 0; i < MAX_LOAD_LEVEL; i++) {
			const auto level = outs.getIntField(("loadLevel" + std::to_string(i + 1)).c_str(), 0);
			const auto it = levelSets.find(level);
			sets[i] = it != levelSets.end() ? it->second : 0;
		}
		loadOuts.insert_or_assign(outs.getIntField("id", 0), sets);
		outs.nextRow();
	}
	outs.finalize();

	auto launchers = CDClientDatabase::ExecuteQuery("SELECT id, skillLoadOutID FROM ProjectileLauncherComponent");
	while (!launchers.eof()) {
		const auto it = loadOuts.find(launchers.getIntField("skillLoadOutID", 0));
		if (it != loadOuts.end()) entries.insert_or_assign(launchers.getIntField("id", 0), it->second);
		launchers.nextRow();
	}
	launchers.finalize();
}

int32_t CDProjectileLauncherComponentTable::GetSkillSetID(const int32_t componentID, const int32_t loadLevel) const {
	if (loadLevel < 1 || loadLevel > MAX_LOAD_LEVEL) return 0;
	const auto& entries = GetEntries();
	const auto it = entries.find(componentID);
	return it != entries.end() ? it->second[loadLevel - 1] : 0;
}
