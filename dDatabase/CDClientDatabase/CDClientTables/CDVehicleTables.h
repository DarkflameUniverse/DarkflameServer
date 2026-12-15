#pragma once
#include "CDTable.h"

#include <string>
#include <unordered_map>
#include <vector>

// RacingModuleComponent: what a car part (an item with component 63) adds to the car's five racing stats
struct CDRacingModuleComponent {
	float topSpeed{};
	float acceleration{};
	float handling{};
	float stability{};
	float imagination{};
};

class CDRacingModuleComponentTable : public CDTable<CDRacingModuleComponentTable, std::unordered_map<uint32_t, CDRacingModuleComponent>> {
public:
	void LoadValuesFromDatabase();

	// The row of a component id, or nullptr
	const CDRacingModuleComponent* GetByID(uint32_t id) const;

	using CDTable::GetEntriesMutable;
};

// VehicleStatMap: how much one point of a racing stat (TopSpeed, Acceleration, Handling, Stability, Imagination) adds
// to a vehicle physics value (a VehiclePhysics column)
struct CDVehicleStatMap {
	uint32_t id{};
	std::string moduleStat;
	std::string havokStat;
	float havokChangePerModuleStat{};
};

class CDVehicleStatMapTable : public CDTable<CDVehicleStatMapTable, std::vector<CDVehicleStatMap>> {
public:
	void LoadValuesFromDatabase();

	using CDTable::GetEntries;
	using CDTable::GetEntriesMutable;
};

// VehiclePhysics: a vehicle's physics values by column name (the stat map names the columns it changes)
using CDVehiclePhysics = std::unordered_map<std::string, float>;

class CDVehiclePhysicsTable : public CDTable<CDVehiclePhysicsTable, std::unordered_map<uint32_t, CDVehiclePhysics>> {
public:
	void LoadValuesFromDatabase();

	// The row of a component id, or nullptr
	const CDVehiclePhysics* GetByID(uint32_t id) const;

	using CDTable::GetEntriesMutable;
};
