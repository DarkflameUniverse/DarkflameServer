#pragma once

// Custom Classes
#include "CDTable.h"
#include "dCommonVars.h"

// A jetpack pad's row. An empty (NULL) column keeps the client's default, as the client reads it.
struct CDJetPackPadComponent {
	uint32_t id{};
	// The distance across from the pad a player may fly (0: no limit across)
	float xDistance{ 0.0f };
	// The height above or below the pad a player may fly (0: no limit up)
	float yDistance{ 0.0f };
	// How far inside either limit the warning starts
	float warnDistance{ 15.0f };
	// The blocker object the pad spawns for its player (LOT_NULL: none)
	LOT lotBlocker{ LOT_NULL };
	// The warning volume spawned with the blocker (LOT_NULL: none)
	LOT lotWarningVolume{ LOT_NULL };
};

class CDJetPackPadComponentTable : public CDTable<CDJetPackPadComponentTable, std::vector<CDJetPackPadComponent>> {
public:
	void LoadValuesFromDatabase();

	// The row with this id, nullptr without one
	const CDJetPackPadComponent* GetByID(uint32_t id) const;
};
