#ifndef TRADECOMPONENT_H
#define TRADECOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"
#include "dCommonVars.h"

#include <functional>
#include <optional>
#include <vector>

class InventoryComponent;

namespace GameMessages {
	struct ClientTradeRequest;
	struct ClientTradeCancel;
	struct ClientTradeAccept;
	struct ClientTradeUpdate;
}

struct TradeItem {
	LWOOBJID itemId;
	LOT itemLot;
	uint32_t itemCount;

	bool operator==(const TradeItem& other) const = default;
};

// What a player holds of an item they offered
struct HeldTradeItem {
	LOT lot;
	uint32_t count;
	// The trade window takes neither a bound item nor an equipped one
	bool bound = false;
	bool equipped = false;
	// Nor an item the player may not delete, nor a brick built model or a pet name that is not approved
	bool deletable = true;
	bool approved = true;
};

struct LwoNameValue;

// ServerTradeInitialReply's resultType: what became of a trade request, told to the player who sent it. The client
// puts it in chat ("Trade invitation sent.", "User not in zone.", "Player out of range.", "Player already trading.";
// LWOTradeComponent::SendMessage).
enum class eTradeInviteResult : int32_t {
	NOT_FOUND = 0,
	INVITE_SENT,
	OUT_OF_RANGE,
	ALREADY_TRADING,
	GENERAL_ERROR
};

/**
 * The player's trade (94), as the client's: only the player the client controls has one (the client adds it with the
 * player's other own components, not from the registry). The client sends its trade messages (a request, its offer, its
 * accept, a cancel) to its player; they are heard only from that player, and only for the trade the player is in. Each
 * player's component holds their own side of the trade (their partner, their offer, their accept), as the client's
 * does; what the partner is told goes through the partner's component. Nothing of it is sent in a construction.
 */
class TradeComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::TRADE;

	TradeComponent(Entity* parent, const int32_t componentID);

	/**
	 * Checks the items a player offered against the items they hold.
	 * @param offered the items as the player sent them
	 * @param findHeld gives the held item with an ID, or nothing if the player has no such item
	 * @return the offer with every LOT taken from the held item and every count limited to the held count,
	 * or nothing if the offer names an item the player does not hold, the same item twice, a count of 0,
	 * a bound or equipped item, an item the player may not delete, a brick built model that is not approved, a pet
	 * whose name is waiting for moderation, rejected or has to be renamed,
	 * or more items than the trade window has slots
	 */
	static std::optional<std::vector<TradeItem>> ResolveOffer(
		const std::vector<TradeItem>& offered,
		const std::function<std::optional<HeldTradeItem>(LWOOBJID)>& findHeld);

	/**
	 * Gives the lookup ResolveOffer needs for the items in an inventory
	 */
	static std::function<std::optional<HeldTradeItem>(LWOOBJID)> HeldIn(const InventoryComponent& inventory);

	/**
	 * Whether the trade window takes an item for its moderation status. Only a brick built model has one,
	 * the userModelMod of its config, and only an approved one is taken.
	 */
	static bool IsApproved(LOT lot, const LwoNameValue& config);

	/**
	 * Whether the trade window takes a pet for the moderation status of its name. The client shows a pet as
	 * moderated (the only value the window takes) when it has no name yet, an approved one or status 5; a name
	 * waiting for moderation, a rejected one and one that has to be renamed keep the pet out of the window.
	 */
	static bool IsPetNameTradable(int32_t moderationStatus);

	// The item a brick built model is
	static constexpr LOT BrickBuiltModelLot = 6662;

	// The userModelMod of an approved model
	static constexpr int32_t ApprovedModerationStatus = 1;

	// The slots one side of the trade window has
	static constexpr uint32_t MaxOfferedItems = 8;

	// The reply to requester's trade request to an invitee who is (or is not) in this world: an invitee in a trade
	// with someone else (inviteePartner) is already trading
	static eTradeInviteResult InviteResult(bool inviteeFound, LWOOBJID inviteePartner, LWOOBJID requester);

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

	// The player's object is going away: the trade ends as when the player leaves
	void Shutdown() override;

	// Whether the player is in a trade: one they asked for, or one they were invited to and have not turned down
	bool IsTrading() const { return m_Partner != LWOOBJID_EMPTY; }

	// The other player of the trade, or LWOOBJID_EMPTY
	LWOOBJID GetPartner() const { return m_Partner; }

	// The trade's ID, which both players' components hold (the economy records and the traded items carry it)
	LWOOBJID GetTradeId() const { return m_TradeId; }

	// Whether the player has given their final accept
	bool GetAccepted() const { return m_Accepted; }

	// The player's own side of the trade
	uint64_t GetOfferedCoins() const { return m_Coins; }
	const std::vector<TradeItem>& GetOfferedItems() const { return m_Items; }

	/**
	 * Ends the trade for both players, with nothing changing hands. Each player in the world hears ServerTradeCancel
	 * (the one who asked for the trade first), except the canceller.
	 * @param canceller the player who ended it, or LWOOBJID_EMPTY to tell both
	 */
	void CancelTrade(LWOOBJID canceller);

private:
	// Starts a trade between this player (who asked) and the invitee
	void BeginTrade(TradeComponent& invitee);

	// Forgets this player's side of the trade
	void ClearTrade();

	// The other player's trade component, if that player is in the world and still in this trade
	TradeComponent* GetPartnerTrade() const;

	// The player's accept (bFirst: the first one, which does not complete the trade); the partner hears it, and once
	// both have given their final accept the trade is performed
	void SetAccepted(bool bFirst);

	// Tells the partner this player's offer
	void SendUpdateToPartner() const;

	/**
	 * Whether the trade can be performed as it stands: both players are in the world, have the coins asked of them,
	 * hold the items they offered in the quantities offered (and still of the kind the trade window takes) and have
	 * room for what they get. Called on the requester's component.
	 */
	bool CanPerform(const TradeComponent& partner) const;

	// Performs the trade if CanPerform, else changes nothing. Called on the requester's component.
	void Perform(TradeComponent& partner);

	// The other player, the trade and whether this player asked for it (their side comes first in what is sent)
	LWOOBJID m_Partner = LWOOBJID_EMPTY;
	LWOOBJID m_TradeId = LWOOBJID_EMPTY;
	bool m_IsRequester = false;

	// This player's offer
	uint64_t m_Coins = 0;
	std::vector<TradeItem> m_Items{};

	// This player's final accept
	bool m_Accepted = false;
};

#endif // TRADECOMPONENT_H
