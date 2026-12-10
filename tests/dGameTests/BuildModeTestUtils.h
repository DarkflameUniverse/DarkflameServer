#ifndef BUILDMODETESTUTILS_H
#define BUILDMODETESTUTILS_H

#include "PropertyEditorComponent.h"
#include "Entity.h"

// Reads and sets a player's build mode in the tests, wherever the server keeps it
namespace BuildModeTestUtils {
	inline bool InBuildMode(Entity& player) { return PropertyEditorComponent::InBuildMode(&player); }
	inline void SetBuildMode(Entity& player, const bool on) { player.GetComponent<PropertyEditorComponent>()->SetBuildMode(on); }
}

#endif // BUILDMODETESTUTILS_H
