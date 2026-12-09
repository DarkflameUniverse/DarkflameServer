#ifndef PLAYERPETTAMINGCOMPONENT_H
#define PLAYERPETTAMINGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * The player's pet taming (87), as the client's: only the player the client controls has one (the client adds it with
 * the player's other own components, not from the registry). The client addresses the taming minigame's messages to it.
 * Nothing of it is sent in a construction.
 */
class PlayerPetTamingComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PET_TAMING_CONTROL;

	PlayerPetTamingComponent(Entity* parent, const int32_t componentID);
};

#endif // PLAYERPETTAMINGCOMPONENT_H
