#include "CDVehicleTables.h"

void CDRacingModuleComponentTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM RacingModuleComponent;");
	while (!tableData.eof()) {
		const auto id = static_cast<uint32_t>(tableData.getIntField("id", -1));
		entries[id] = CDRacingModuleComponent{
			static_cast<float>(tableData.getFloatField("topSpeed", 0.0)),
			static_cast<float>(tableData.getFloatField("acceleration", 0.0)),
			static_cast<float>(tableData.getFloatField("handling", 0.0)),
			static_cast<float>(tableData.getFloatField("stability", 0.0)),
			static_cast<float>(tableData.getFloatField("imagination", 0.0)),
		};
		tableData.nextRow();
	}
	tableData.finalize();
}

const CDRacingModuleComponent* CDRacingModuleComponentTable::GetByID(const uint32_t id) const {
	const auto& entries = GetEntries();
	const auto it = entries.find(id);
	return it == entries.end() ? nullptr : &it->second;
}

void CDVehicleStatMapTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM VehicleStatMap;");
	while (!tableData.eof()) {
		entries.push_back(CDVehicleStatMap{
			static_cast<uint32_t>(tableData.getIntField("id", 0)),
			tableData.getStringField("ModuleStat", ""),
			tableData.getStringField("HavokStat", ""),
			static_cast<float>(tableData.getFloatField("HavokChangePerModuleStat", 0.0)),
		});
		tableData.nextRow();
	}
	tableData.finalize();
}

void CDVehiclePhysicsTable::LoadValuesFromDatabase() {
	auto& entries = GetEntriesMutable();
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM VehiclePhysics;");
	while (!tableData.eof()) {
		auto& row = entries[static_cast<uint32_t>(tableData.getIntField("id", -1))];
		for (int column = 0; column < tableData.numFields(); column++) {
			const auto type = tableData.fieldDataType(column);
			if (type != SQLITE_FLOAT && type != SQLITE_INTEGER) continue;
			row[tableData.fieldName(column)] = static_cast<float>(tableData.getFloatField(column, 0.0));
		}
		tableData.nextRow();
	}
	tableData.finalize();
}

const CDVehiclePhysics* CDVehiclePhysicsTable::GetByID(const uint32_t id) const {
	const auto& entries = GetEntries();
	const auto it = entries.find(id);
	return it == entries.end() ? nullptr : &it->second;
}
