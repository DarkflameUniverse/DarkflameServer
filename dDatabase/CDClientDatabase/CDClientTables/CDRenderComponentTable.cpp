#include "CDRenderComponentTable.h"

#include "GeneralUtils.h"
#include "Logger.h"

namespace {
	void ReadEntry(CppSQLite3Query& tableData, CDRenderComponent& entry) {
		entry.renderAsset = tableData.getStringField("render_asset", "");
		entry.defaultWrapperAsset = tableData.getStringField("defaultWrapperAsset", "");

		const std::string animationGroupIDs = tableData.getStringField("animationGroupIDs", "");
		if (animationGroupIDs.empty()) return;

		for (const auto& groupId : GeneralUtils::SplitString(animationGroupIDs, ',')) {
			const auto groupIdInt = GeneralUtils::TryParse<int32_t>(groupId);
			if (!groupIdInt) {
				LOG("bad animation group Id %s", groupId.c_str());
				continue;
			}

			entry.animationGroupIDs.push_back(groupIdInt.value());
		}
	}
}

void CDRenderComponentTable::LoadValuesFromDatabase() {
	auto tableData = CDClientDatabase::ExecuteQuery(
		"SELECT r.id AS id, r.render_asset AS render_asset, r.animationGroupIDs AS animationGroupIDs, w.defaultWrapperAsset AS defaultWrapperAsset "
		"FROM RenderComponent r LEFT JOIN RenderComponentWrapper w ON w.id = r.id;");
	auto& entries = GetEntriesMutable();
	while (!tableData.eof()) {
		const auto [it, inserted] = entries.try_emplace(tableData.getIntField("id", -1));
		if (inserted) ReadEntry(tableData, it->second);

		tableData.nextRow();
	}
}

const CDRenderComponent& CDRenderComponentTable::GetByID(const int32_t componentID) {
	const auto [it, inserted] = GetEntriesMutable().try_emplace(componentID);
	if (!inserted) return it->second;

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT r.render_asset AS render_asset, r.animationGroupIDs AS animationGroupIDs, w.defaultWrapperAsset AS defaultWrapperAsset "
		"FROM RenderComponent r LEFT JOIN RenderComponentWrapper w ON w.id = r.id WHERE r.id = ?;");
	query.bind(1, componentID);

	auto tableData = query.execQuery();
	if (!tableData.eof()) ReadEntry(tableData, it->second);

	return it->second;
}
