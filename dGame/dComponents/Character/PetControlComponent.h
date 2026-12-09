#ifndef PETCONTROLCOMPONENT_H
#define PETCONTROLCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * The player's pet control (34), as the client's: only the player the client controls has one (the client adds it with
 * the player's other own components, not from the registry). The client addresses the pet's despawn to it; the pet
 * itself is the PetComponent of the pet that is out for the player. Nothing of it is sent in a construction.
 */
class PetControlComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PET_CONTROL;

	PetControlComponent(Entity* parent, const int32_t componentID);
};

#endif // PETCONTROLCOMPONENT_H
