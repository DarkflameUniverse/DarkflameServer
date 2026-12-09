#ifndef MODULARBUILDCOMPONENT_H
#define MODULARBUILDCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct ModularBuildFinish;
	struct SetBuildMode;
}

/**
 * Modular build (rocket and car building), as the client's LWOModularBuildComponent makes it from the registry. Nothing of it is sent in a construction.
 * The build border next to it (BuildBorderComponent) starts the build; this takes the player's messages of it.
 */
class ModularBuildComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::REBUILD;

	ModularBuildComponent(Entity* parent, const int32_t componentID);

	// The player finished the build with these parts (3: a rocket, 7: a car). Only a player that used this border is
	// heard, and the parts must be theirs: the finished build goes to their models.
	bool MsgModularBuildFinish(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildFinish>& event);

	// The player started or stopped building here (the client's SetBuildMode): they name themselves, and going in needs
	// that they used this border. They alone are told.
	bool MsgSetBuildMode(GameMessages::NetGameMsgEvent<GameMessages::SetBuildMode>& event);
};

#endif // MODULARBUILDCOMPONENT_H
