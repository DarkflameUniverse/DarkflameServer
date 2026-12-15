#include "CDBehaviorParameterTable.h"

#include <algorithm>
#include <unordered_map>

namespace {
	// Parameter names by ID and IDs by name; kept across reloads so an ID always means the same name
	std::unordered_map<std::string, uint16_t> m_ParameterIDs;
	std::vector<std::string> m_ParameterNames;

	bool Before(const CDBehaviorParameter& left, const CDBehaviorParameter& right) {
		return left.behaviorID != right.behaviorID ? left.behaviorID < right.behaviorID : left.parameterID < right.parameterID;
	}

	bool SameKey(const CDBehaviorParameter& left, const CDBehaviorParameter& right) {
		return left.behaviorID == right.behaviorID && left.parameterID == right.parameterID;
	}
};

void CDBehaviorParameterTable::LoadValuesFromDatabase() {
	auto tableData = CDClientDatabase::ExecuteQuery("SELECT * FROM BehaviorParameter");
	auto& entries = GetEntriesMutable();
	entries.clear();
	while (!tableData.eof()) {
		const uint32_t behaviorID = tableData.getIntField("behaviorID", -1);
		std::string name = tableData.getStringField("parameterID", "");
		auto parameter = m_ParameterIDs.find(name);
		if (parameter == m_ParameterIDs.end()) {
			parameter = m_ParameterIDs.emplace(name, static_cast<uint16_t>(m_ParameterNames.size())).first;
			m_ParameterNames.push_back(std::move(name));
		}
		entries.push_back({ behaviorID, parameter->second, tableData.getFloatField("value", -1.0f) });
		tableData.nextRow();
	}
	tableData.finalize();

	// Sorted for lookups; a repeated behavior and parameter keeps its first row, as the map did
	std::stable_sort(entries.begin(), entries.end(), Before);
	entries.erase(std::unique(entries.begin(), entries.end(), SameKey), entries.end());
	entries.shrink_to_fit();
}

float CDBehaviorParameterTable::GetValue(const uint32_t behaviorID, const std::string& name, const float defaultValue) {
	const auto parameter = m_ParameterIDs.find(name);
	if (parameter == m_ParameterIDs.end()) return defaultValue;

	const auto& entries = GetEntries();
	const CDBehaviorParameter key{ behaviorID, parameter->second, 0.0f };
	const auto it = std::lower_bound(entries.begin(), entries.end(), key, Before);
	return it != entries.end() && SameKey(*it, key) ? it->value : defaultValue;
}

std::map<std::string, float> CDBehaviorParameterTable::GetParametersByBehaviorID(uint32_t behaviorID) {
	const auto& entries = GetEntries();
	std::map<std::string, float> returnInfo;
	auto it = std::lower_bound(entries.begin(), entries.end(), CDBehaviorParameter{ behaviorID, 0, 0.0f }, Before);
	for (; it != entries.end() && it->behaviorID == behaviorID; ++it) {
		returnInfo.emplace(m_ParameterNames[it->parameterID], it->value);
	}
	return returnInfo;
}
