#pragma once

#include "CDTable.h"
#include "dCommonVars.h"

#include <algorithm>
#include <array>
#include <string_view>

// A smashable chain: smashing its target objects one after another climbs its levels, and while a level is active
// the chain's loot replaces the smashed object's own. One SmashableChainIndex row with its SmashableChain rows.
struct CDSmashableChain {
	// How many levels a chain has (the client keeps 4)
	static constexpr size_t MAX_LEVELS = 4;

	// One level of a chain (a SmashableChain row)
	struct Level {
		int32_t lootMatrixID{};
		int32_t rarityTableIndex{};
		int32_t currencyIndex{};
		int32_t currencyLevel{};
		// The smashes the level takes
		int32_t smashCount{ 1 };
		// Seconds the level lasts (0: no limit)
		int32_t timeLimit{};
	};

	int32_t id{};
	// The chain stays at its last level once it is full instead of ending
	bool continuous{};
	// The LOTs whose smashes count ("targetGroup", ','-separated)
	std::vector<LOT> targets;
	std::array<Level, MAX_LEVELS> levels{};

	bool HasTarget(const LOT lot) const { return std::find(targets.begin(), targets.end(), lot) != targets.end(); }

	// The LOTs of a targetGroup value ("1947" or "1947,1948"); each entry is read as an integer the way the client
	// reads it (a bad entry reads as 0)
	static std::vector<LOT> ParseTargets(std::string_view targetGroup);
};

// SmashableChainIndex and SmashableChain
class CDSmashableChainTable : public CDTable<CDSmashableChainTable, std::vector<CDSmashableChain>> {
public:
	void LoadValuesFromDatabase();
	const std::vector<CDSmashableChain>& GetChains() const { return GetEntries(); }
};
