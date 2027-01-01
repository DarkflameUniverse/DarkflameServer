/*
 * Darkflame Universe
 * Copyright 2024
 */

#ifndef PROPERTYCOMPONENT_H
#define PROPERTYCOMPONENT_H

#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct GetObjectReportInfo;
};

/**
 * This component is unused and has no functionality
 */
class PropertyComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROPERTY;
	explicit PropertyComponent(Entity* const parentEntity, const int32_t componentID);

	/**
	 * Pushes this component's info to an object report
	 * @param reportInfo The report to fill
	 * @return Whether the report was filled
	 */
	bool MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);
};

#endif // !PROPERTYCOMPONENT_H
