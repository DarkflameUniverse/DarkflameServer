#ifndef BUILDMODETESTUTILS_H
#define BUILDMODETESTUTILS_H

#include "Character.h"
#include "Entity.h"

// Reads and sets a player's build mode in the tests, wherever the server keeps it
namespace BuildModeTestUtils {
	inline bool InBuildMode(Entity& player) { return player.GetCharacter()->GetBuildMode(); }
	inline void SetBuildMode(Entity& player, const bool on) { player.GetCharacter()->SetBuildMode(on); }
}

#endif // BUILDMODETESTUTILS_H
