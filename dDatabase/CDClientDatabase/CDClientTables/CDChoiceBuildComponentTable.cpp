#include "CDChoiceBuildComponentTable.h"

#include "GeneralUtils.h"

void CDChoiceBuildComponentTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM ChoiceBuildComponent");
	while (!tableData.eof()) {
		auto& entry = entries.emplace_back();
		entry.id = tableData.getIntField("id", -1);
		entry.selections = ParseSelections(tableData.getStringField("selections", ""));
		if (!tableData.fieldIsNull("imaginationOverride")) entry.imaginationOverride = tableData.getIntField("imaginationOverride", -1);

		tableData.nextRow();
	}

	tableData.finalize();
}

const CDChoiceBuildComponent* CDChoiceBuildComponentTable::GetByID(const uint32_t id) const {
	for (const auto& entry : GetEntries()) {
		if (entry.id == id) return &entry;
	}

	return nullptr;
}

std::vector<LOT> CDChoiceBuildComponentTable::ParseSelections(const std::string_view text) {
	std::vector<LOT> selections;
	for (const auto& part : GeneralUtils::SplitString(text, ',')) {
		const auto first = part.find_first_not_of(" \t");
		if (first == std::string::npos) continue;
		const auto last = part.find_last_not_of(" \t");
		const auto lot = GeneralUtils::TryParse<LOT>(std::string_view{ part }.substr(first, last - first + 1));
		if (lot) selections.push_back(*lot);
	}

	return selections;
}
