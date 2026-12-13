#pragma once

// Custom Classes
#include "CDTable.h"
#include "dCommonVars.h"

#include <optional>

struct CDChoiceBuildComponent {
	uint32_t id;
	// The LOTs a player picks from, in order: a pick's index is its place here, from 0
	std::vector<LOT> selections;
	// The imagination a player needs to use it; none: no check
	std::optional<int32_t> imaginationOverride;
};

class CDChoiceBuildComponentTable : public CDTable<CDChoiceBuildComponentTable, std::vector<CDChoiceBuildComponent>> {
public:
	void LoadValuesFromDatabase();

	// The row with this id, nullptr without one
	const CDChoiceBuildComponent* GetByID(uint32_t id) const;

	// The selections text as the client reads it: LOTs split on ',' ';' or ':', in order (spaces around them allowed)
	static std::vector<LOT> ParseSelections(const std::string& text);
};
