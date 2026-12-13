#include "CDChoiceBuildComponentTable.h"

#include "GeneralUtils.h"


void CDChoiceBuildComponentTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM ChoiceBuildComponent");
	while (!tableData.eof()) {
		CDChoiceBuildComponent entry;
		entry.id = tableData.getIntField("id", -1);
		entry.selections = ParseSelections(tableData.getStringField("selections", ""));
		if (!tableData.fieldIsNull("imaginationOverride")) entry.imaginationOverride = tableData.getIntField("imaginationOverride", -1);

		entries.push_back(entry);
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

std::vector<LOT> CDChoiceBuildComponentTable::ParseSelections(const std::string& text) {
	std::vector<LOT> selections;
	std::string current;
	const auto flush = [&selections, &current]() {
		const auto first = current.find_first_not_of(" \t");
		const auto last = current.find_last_not_of(" \t");
		const auto lot = first == std::string::npos ? std::nullopt : GeneralUtils::TryParse<LOT>(current.substr(first, last - first + 1));
		if (lot) selections.push_back(*lot);
		current.clear();
	};
	for (const char c : text) {
		if (c == ',' || c == ';' || c == ':') flush();
		else current += c;
	}
	flush();
	return selections;
}
