#ifndef PHYSICSSYSTEMCOMPONENT_H
#define PHYSICSSYSTEMCOMPONENT_H

#include "Entity.h"
#include "PhysicsComponent.h"
#include "eReplicaComponentType.h"
#include "ObjectLoadState.h"

/**
 * Physics system, as the client's physics system component makes it from the registry; like the client's, a physics component (LWOBasePhysComponent).
 * It sends the position block every physics component writes (flag, position, rotation), as the client reads it.
 */
class PhysicsSystemComponent final : public PhysicsComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PHYSICS_SYSTEM;

	PhysicsSystemComponent(Entity* parent, const int32_t componentID) : PhysicsComponent(parent, componentID) {
		m_Position = m_Parent->GetDefaultPosition();
		m_Rotation = m_Parent->GetDefaultRotation();
	}

	// LWOPhysicsSystemComponent::Allocator: from the registry entry, or left to the model case for a model with behaviors
	static void Allocator(Entity& entity, ObjectLoadState& state) {
		const auto id = state.GetComponentID(ComponentType, -1);
		if (id < 0) return;
		if (state.hasModelBehaviors) state.modelPhysicsComponentID = id;
		else entity.AddComponent<PhysicsSystemComponent>(id);
	}
};

#endif // PHYSICSSYSTEMCOMPONENT_H
