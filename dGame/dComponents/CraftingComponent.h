#ifndef CRAFTINGCOMPONENT_H
#define CRAFTINGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * Crafting (107), the crafting window's component, as the client makes it from the registry (only the player, LOT 1,
 * lists it). The client makes it last, and only when the game version the server announces at login
 * (version_current) is above 999, so with 1.10.64 (version 10) no object gets one. Crafting never shipped: nothing of
 * it is sent or done on the server.
 */
class CraftingComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CRAFTING;

	CraftingComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}

	// The last game version without crafting
	static constexpr uint16_t LastVersionWithoutCrafting = 999;

	// Whether objects get one: the version_current the login response announces is above 999
	static bool IsMade();
};

#endif // CRAFTINGCOMPONENT_H
