#pragma once

// Custom Classes
#include "CDTable.h"

#include <cstdint>
#include <string>
#include <vector>

struct CDRenderComponent {
	std::string renderAsset;                 //!< The nif or kfm of the object
	std::string defaultWrapperAsset;         //!< The asset the client wraps the object in, from RenderComponentWrapper
	std::vector<int32_t> animationGroupIDs;  //!< The animation groups of the object
};

// Entries are read the first time they are asked for and kept, including the ones that do not exist.
class CDRenderComponentTable : public CDTable<CDRenderComponentTable, std::map<int32_t, CDRenderComponent>> {
public:
	void LoadValuesFromDatabase();
	// Gets an entry by ID, or an empty one if there is none
	const CDRenderComponent& GetByID(const int32_t componentID);
};
