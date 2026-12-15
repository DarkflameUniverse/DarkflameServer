#pragma once

// Custom Classes
#include "CDTable.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// One BehaviorParameter row. The table is kept as these rows sorted by behavior and parameter (12 bytes a row; a
// hash map of the 220k rows took about 9 MB per world).
struct CDBehaviorParameter {
	uint32_t behaviorID;
	uint16_t parameterID; //!< Index into the table's parameter names
	float value;
};

class CDBehaviorParameterTable : public CDTable<CDBehaviorParameterTable, std::vector<CDBehaviorParameter>> {
public:
	void LoadValuesFromDatabase();

	float GetValue(const uint32_t behaviorID, const std::string& name, const float defaultValue = 0);

	std::map<std::string, float> GetParametersByBehaviorID(uint32_t behaviorID);
};
