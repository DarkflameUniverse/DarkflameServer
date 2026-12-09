#ifndef STATUSEFFECTCOMPONENT_H
#define STATUSEFFECTCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * Status effects (91), as the client makes them: no registry entry has one; every object with a destroyable registry
 * entry gets one (id -1) right in front of its buff component. The client keeps its skill behaviors' timed parts in it
 * (duration, attack delay, charge up, forced movement, on-kill faction); the server runs those in its behaviors, and
 * nothing of it is sent.
 */
class StatusEffectComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::STATUS_EFFECT;

	StatusEffectComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}
};

#endif // STATUSEFFECTCOMPONENT_H
