#include "CDSmashableChainTable.h"

#include <cstdlib>
#include <string>

std::vector<LOT> CDSmashableChain::ParseTargets(const std::string_view targetGroup) {
	std::vector<LOT> targets;
	size_t start = 0;
	while (start <= targetGroup.size()) {
		const auto comma = targetGroup.find(',', start);
		const auto end = comma == std::string_view::npos ? targetGroup.size() : comma;
		const std::string entry(targetGroup.substr(start, end - start));
		if (!entry.empty()) targets.push_back(static_cast<LOT>(std::atoi(entry.c_str())));
		if (comma == std::string_view::npos) break;
		start = comma + 1;
	}
	return targets;
}

namespace {
	// Whether the CDClient has the table (a CDClient without it has no chains)
	bool HasTable(const char* const name) {
		auto query = CDClientDatabase::CreatePreppedStmt("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?;");
		query.bind(1, name);
		auto result = query.execQuery();
		return !result.eof();
	}
}

void CDSmashableChainTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	entries.clear();
	if (!HasTable("SmashableChainIndex") || !HasTable("SmashableChain")) return;

	auto chains = CDClientDatabase::ExecuteQuery("SELECT id, targetGroup, continuous FROM SmashableChainIndex");
	while (!chains.eof()) {
		CDSmashableChain chain;
		chain.id = chains.getIntField("id", 0);
		chain.targets = CDSmashableChain::ParseTargets(chains.getStringField("targetGroup", ""));
		chain.continuous = chains.getIntField("continuous", 0) != 0;
		entries.push_back(std::move(chain));
		chains.nextRow();
	}
	chains.finalize();

	auto levels = CDClientDatabase::ExecuteQuery("SELECT * FROM SmashableChain");
	while (!levels.eof()) {
		const auto chainIndex = levels.getIntField("chainIndex", 0);
		// chainLevel counts from 1
		const auto chainLevel = levels.getIntField("chainLevel", 0) - 1;
		auto chain = std::find_if(entries.begin(), entries.end(), [chainIndex](const CDSmashableChain& c) { return c.id == chainIndex; });
		if (chain != entries.end() && chainLevel >= 0 && chainLevel < static_cast<int32_t>(CDSmashableChain::MAX_LEVELS)) {
			auto& level = chain->levels[chainLevel];
			level.lootMatrixID = levels.getIntField("lootMatrixID", 0);
			level.rarityTableIndex = levels.getIntField("rarityTableIndex", 0);
			level.currencyIndex = levels.getIntField("currencyIndex", 0);
			level.currencyLevel = levels.getIntField("currencyLevel", 0);
			level.smashCount = levels.getIntField("smashCount", 1);
			level.timeLimit = levels.getIntField("timeLimit", 0);
		}
		levels.nextRow();
	}
}
