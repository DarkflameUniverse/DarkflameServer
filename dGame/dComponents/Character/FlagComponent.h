#ifndef FLAGCOMPONENT_H
#define FLAGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct GetFlag;
	struct SetFlag;
}

/**
 * The player's flags (58), as the client's flag component: only the player the client controls has one (the client
 * adds it with the player's other own components, not from the registry). The flags themselves are kept by the
 * Character; this answers GetFlag and the client's SetFlag. Nothing of it is sent in a construction.
 */
class FlagComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PLAYER_FLAG;

	FlagComponent(Entity* parent, const int32_t componentID);

	// Whether the player has a flag set (asked by scripts and the server)
	bool MsgGetFlag(GameMessages::GetFlag& msg);

	// The client set or cleared a flag. Only for the player that sent it, and not for a flag only the server may set
	// (the client's own flag component refuses those too).
	bool MsgSetFlag(GameMessages::NetGameMsgEvent<GameMessages::SetFlag>& event);
};

#endif // FLAGCOMPONENT_H
