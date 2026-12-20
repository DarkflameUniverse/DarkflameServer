#include "MySQLDatabase.h"

void MySQLDatabase::InsertUgcBuild(const std::string& modules, const LWOOBJID bigId, const std::optional<LWOOBJID> characterId, const LWOOBJID combinationId) {
	ExecuteInsert("INSERT INTO ugc_modular_build (ugc_id, ldf_config, character_id, combination_id) VALUES (?,?,?,?)", bigId, modules, characterId, combinationId);
}

void MySQLDatabase::DeleteUgcBuild(const LWOOBJID bigId) {
	ExecuteDelete("DELETE FROM ugc_modular_build WHERE ugc_id = ?;", bigId);
}

std::optional<IUgcModularBuild::Build> MySQLDatabase::GetUgcBuild(const LWOOBJID bigId) {
	auto result = ExecuteSelect("SELECT ugc_id, ldf_config, combination_id FROM ugc_modular_build WHERE ugc_id = ? LIMIT 1;", bigId);
	if (!result->next()) return std::nullopt;

	return IUgcModularBuild::Build{
		.id = result->getInt64("ugc_id"),
		.modules = result->getString("ldf_config").c_str(),
		.combinationId = result->getInt64("combination_id")
	};
}

void MySQLDatabase::SetModularBuildCombination(const LWOOBJID bigId, const LWOOBJID combinationId) {
	ExecuteUpdate("UPDATE ugc_modular_build SET combination_id = ? WHERE ugc_id = ?;", combinationId, bigId);
}
