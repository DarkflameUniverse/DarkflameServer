#include "CDJetPackPadComponentTable.h"

void CDJetPackPadComponentTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM JetPackPadComponent");
	while (!tableData.eof()) {
		CDJetPackPadComponent entry;
		entry.id = tableData.getIntField("id", -1);
		if (!tableData.fieldIsNull("xDistance")) entry.xDistance = tableData.getFloatField("xDistance", 0.0f);
		if (!tableData.fieldIsNull("yDistance")) entry.yDistance = tableData.getFloatField("yDistance", 0.0f);
		if (!tableData.fieldIsNull("warnDistance")) entry.warnDistance = tableData.getFloatField("warnDistance", 15.0f);
		if (!tableData.fieldIsNull("lotBlocker")) entry.lotBlocker = tableData.getIntField("lotBlocker", LOT_NULL);
		if (!tableData.fieldIsNull("lotWarningVolume")) entry.lotWarningVolume = tableData.getIntField("lotWarningVolume", LOT_NULL);

		entries.push_back(entry);
		tableData.nextRow();
	}

	tableData.finalize();
}

const CDJetPackPadComponent* CDJetPackPadComponentTable::GetByID(const uint32_t id) const {
	for (const auto& entry : GetEntries()) {
		if (entry.id == id) return &entry;
	}
	return nullptr;
}
