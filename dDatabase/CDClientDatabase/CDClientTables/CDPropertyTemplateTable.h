#pragma once
#include "CDTable.h"

struct CDPropertyTemplate {
	uint32_t id;
	uint32_t mapID;
	uint32_t vendorMapID;
	std::string spawnName;
	// Sent to the client in DownloadPropertyData; the defaults are what was sent
	// for every property before these columns were read
	float zoneX = 548.0f;
	float zoneY = 406.0f;
	float zoneZ = 178.0f;
	float maxBuildHeight = 128.0f;
	// The property's type (0 premiere, 1 prize, 2 LUP, 3 Headspace) and its size code (how its build area is given:
	// 0 the boundary path, 1 the entire zone, 2 a generated rectangle), as the level's property path has them
	uint32_t type = 0;
	uint32_t sizecode = 0;
	// Also in the level's property path; the clone limit is never sent to the client
	uint32_t cloneLimit = 0;
	uint32_t achievementRequired = 0;
	int64_t minimumPrice = 0;
	int32_t rentDuration = 0;
	int32_t durationType = 0;
};

class CDPropertyTemplateTable : public CDTable<CDPropertyTemplateTable, std::vector<CDPropertyTemplate>> {
public:
	void LoadValuesFromDatabase();

	CDPropertyTemplate GetByMapID(uint32_t mapID);

	// Every row (the news screen's top property slots are chosen from them)
	using CDTable::GetEntries;
};
