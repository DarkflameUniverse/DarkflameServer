#ifndef ARCADECOMPONENT_H
#define ARCADECOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * The jetpack pad (29, named arcade here), as the client makes it from the registry (its JetPackPadComponent row:
 * the area a player's jetpack works in, and the blocker and warning volume objects). Only test objects have one and no
 * level places them, so nothing of it is sent or done on the server.
 */
class ArcadeComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::ARCADE;

	ArcadeComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}
};

#endif // ARCADECOMPONENT_H
