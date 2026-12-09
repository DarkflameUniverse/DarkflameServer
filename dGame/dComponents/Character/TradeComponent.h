#ifndef TRADECOMPONENT_H
#define TRADECOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

/**
 * The player's trade (94), as the client's: only the player the client controls has one (the client adds it with the
 * player's other own components, not from the registry). A trade is between two players; the client keeps its own side
 * in this component and sends its trade messages to its player. Nothing of it is sent in a construction.
 */
class TradeComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::TRADE;

	TradeComponent(Entity* parent, const int32_t componentID);
};

#endif // TRADECOMPONENT_H
