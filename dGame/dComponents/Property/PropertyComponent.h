/*
 * Darkflame Universe
 * Copyright 2024
 */

#ifndef PROPERTYCOMPONENT_H
#define PROPERTYCOMPONENT_H

#include "Entity.h"
#include "Component.h"
#include "NiPoint3.h"
#include "eReplicaComponentType.h"

#include <vector>

class InventoryComponent;

namespace GameMessages {
	struct CheckWithinBounds;
}

/**
 * The property plaque's property component. It answers the within shape preconditions (the thinking hat) against the
 * property; the property's data is kept by the plaque's PropertyManagementComponent.
 */
class PropertyComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROPERTY;
	static constexpr const char16_t* OWN_PROPERTY_MESSAGE = u"%[PRECONDITION_OWN_PROPERTY]";
	static constexpr const char16_t* BOUNDARY_MESSAGE = u"%[PRECONDITION_PROPERTY_BOUNDARY]";

	explicit PropertyComponent(Entity* const parentEntity, const int32_t componentID) noexcept;

	// The requesting item has to be the property owner's (or be the owner); then the box of the point and its half
	// extents has to be inside the property's border, and under its build height when bIncludeHeight is set
	bool MsgCheckWithinBounds(GameMessages::CheckWithinBounds& msg);

	// The answer for a property of this owner, border and build height
	static void AnswerWithinBounds(GameMessages::CheckWithinBounds& msg, LWOOBJID owner, const InventoryComponent* ownerInventory,
		const std::vector<NiPoint3>& border, float maxBuildHeight);
};

#endif // !PROPERTYCOMPONENT_H
