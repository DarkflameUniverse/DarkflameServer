#ifndef TRADECOMPONENT_H
#define TRADECOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct ClientTradeRequest;
	struct ClientTradeCancel;
	struct ClientTradeAccept;
	struct ClientTradeUpdate;
}

/**
 * The player's trade (94), as the client's: only the player the client controls has one (the client adds it with the
 * player's other own components, not from the registry). The client sends its trade messages (a request, its offer, its
 * accept, a cancel) to its player; they are heard only from that player, and only for the trade the player is in (the
 * TradingManager holds a trade, which two players share). Nothing of it is sent in a construction.
 */
class TradeComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::TRADE;

	TradeComponent(Entity* parent, const int32_t componentID);

	// The player asks another player to trade (or accepts an invitation, by asking the player who invited them)
	bool MsgClientTradeRequest(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeRequest>& event);

	// The player's offer: their coins and items, checked against what they hold
	bool MsgClientTradeUpdate(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeUpdate>& event);

	// The player ends their trade
	bool MsgClientTradeCancel(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeCancel>& event);

	// The player accepts the offers (first, then finally)
	bool MsgClientTradeAccept(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeAccept>& event);

	// The player is leaving the world (a disconnect or a zone change destroys it): their trade ends, and their trade
	// partner is told, so nothing is left half done
	static void OnPlayerRemoved(const Entity& player);
};

#endif // TRADECOMPONENT_H
