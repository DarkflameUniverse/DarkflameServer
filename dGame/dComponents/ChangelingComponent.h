#ifndef CHANGELINGCOMPONENT_H
#define CHANGELINGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * Changeling build (51), as the client makes it from the registry: a brick model the client rebuilds into another
 * one itself. Only the Kipper Duel models have one, and no level places their duel; nothing of it is sent or done on
 * the server.
 */
class ChangelingComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CHANGLING;

	ChangelingComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}
};

#endif // CHANGELINGCOMPONENT_H
