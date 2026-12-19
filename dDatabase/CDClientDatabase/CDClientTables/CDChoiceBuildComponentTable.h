#pragma once

#include "CDTable.h"
#include "dCommonVars.h"

#include <optional>
#include <string_view>
#include <vector>

struct CDChoiceBuildComponent {
	uint32_t id{};
	// The LOTs a player picks from, in order. A pick's index is its position in this list.
	std::vector<LOT> selections;
	// The imagination a player needs to use the choice build. No value means no check.
	std::optional<int32_t> imaginationOverride;
};

class CDChoiceBuildComponentTable : public CDTable<CDChoiceBuildComponentTable, std::vector<CDChoiceBuildComponent>> {
public:
	void LoadValuesFromDatabase();

	/**
	 * Gets the choice build row with the given id
	 * @param id The component id
	 * @return The row, or nullptr if there is none
	 */
	[[nodiscard]] const CDChoiceBuildComponent* GetByID(const uint32_t id) const;

	/**
	 * Parses the selections column: LOTs separated by commas, with optional spaces around them
	 * @param text The column text
	 * @return The LOTs that parsed, in order
	 */
	[[nodiscard]] static std::vector<LOT> ParseSelections(const std::string_view text);
};
