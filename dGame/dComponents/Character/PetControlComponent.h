#ifndef PETCONTROLCOMPONENT_H
#define PETCONTROLCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct DespawnPet;
}

/**
 * The player's pet control (34), as the client's: only the player the client controls has one (the client adds it with
 * the player's other own components, not from the registry). It is where the client's pet buttons and the pet's
 * despawn are addressed. The pet itself is the PetComponent of the pet that is out for the player. Nothing of it is sent
 * in a construction.
 */
class PetControlComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PET_CONTROL;

	PetControlComponent(Entity* parent, const int32_t componentID);

	// The player sends their pet away (bDeletePet: for good, else back to the inventory). Only a client's own player's
	// pet that is out is affected.
	bool MsgDespawnPet(GameMessages::NetGameMsgEvent<GameMessages::DespawnPet>& event);
};

#endif // PETCONTROLCOMPONENT_H
