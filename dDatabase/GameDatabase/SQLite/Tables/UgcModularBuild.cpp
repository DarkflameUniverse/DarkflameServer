#include "SQLiteDatabase.h"

void SQLiteDatabase::InsertUgcBuild(const std::string& modules, const LWOOBJID bigId, const std::optional<LWOOBJID> characterId, const LWOOBJID combinationId) {
	ExecuteInsert("INSERT INTO ugc_modular_build (ugc_id, ldf_config, character_id, combination_id) VALUES (?,?,?,?)", bigId, modules, characterId, combinationId);
}

void SQLiteDatabase::DeleteUgcBuild(const LWOOBJID bigId) {
	ExecuteDelete("DELETE FROM ugc_modular_build WHERE ugc_id = ?;", bigId);
}

std::optional<IUgcModularBuild::Build> SQLiteDatabase::GetUgcBuild(const LWOOBJID bigId) {
	auto [_, result] = ExecuteSelect("SELECT ugc_id, ldf_config, combination_id FROM ugc_modular_build WHERE ugc_id = ? LIMIT 1;", bigId);
	if (result.eof()) return std::nullopt;

	return IUgcModularBuild::Build{
		.id = result.getInt64Field("ugc_id"),
		.modules = result.getStringField("ldf_config"),
		.combinationId = result.getInt64Field("combination_id")
	};
}

void SQLiteDatabase::SetModularBuildCombination(const LWOOBJID bigId, const LWOOBJID combinationId) {
	ExecuteUpdate("UPDATE ugc_modular_build SET combination_id = ? WHERE ugc_id = ?;", combinationId, bigId);
}
