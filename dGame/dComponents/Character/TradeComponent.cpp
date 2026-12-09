#include "TradeComponent.h"

#include "Character.h"
#include "ChatPackets.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "Logger.h"
#include "TradeMessages.h"
#include "TradingManager.h"
#include "User.h"
#include "UserManager.h"
#include "ePermissionMap.h"

TradeComponent::TradeComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&TradeComponent::MsgClientTradeRequest);
	RegisterMsg(&TradeComponent::MsgClientTradeUpdate);
	RegisterMsg(&TradeComponent::MsgClientTradeCancel);
	RegisterMsg(&TradeComponent::MsgClientTradeAccept);
}

void TradeComponent::OnPlayerRemoved(const Entity& player) {
	const auto& trade = TradingManager::Instance()->GetPlayerTrade(player.GetObjectID());
	if (trade == nullptr) return;
	// the partner is told; the player who left is not in the world to be
	TradingManager::Instance()->CancelTrade(player.GetObjectID(), trade->GetTradeId());
}

bool TradeComponent::MsgClientTradeRequest(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeRequest>& event) {
	// A player asks for their own trade
	if (!event.SenderIsTarget(m_Parent)) return false;

	const auto& sysAddr = event.IsFromClient() ? event.sysAddr : m_Parent->GetSystemAddress();
	const auto i64Invitee = event.msg.i64Invitee;

	// Check if the player has restricted trade access
	auto* character = m_Parent->GetCharacter();
	if (!character || !character->GetParentUser()) return false;
	const bool restrictTradeOnMute = UserManager::Instance()->GetMuteRestrictTrade();

	if (character->HasPermission(ePermissionMap::RestrictedTradeAccess) || (restrictTradeOnMute && character->GetParentUser()->GetIsMuted())) {
		// Send a message to the player
		ChatPackets::SendSystemMessage(
			sysAddr,
			u"Your character has restricted trade access."
		);

		return true;
	}

	// A player trades with another player, never with themselves
	auto* invitee = i64Invitee != m_Parent->GetObjectID() ? Game::entityManager->GetEntity(i64Invitee) : nullptr;
	const bool inviteeFound = invitee != nullptr && invitee->IsPlayer();

	// Live told the requester what became of the request (ServerTradeInitialReply), also when the request
	// accepts an invitation
	const auto result = TradingManager::InviteResult(inviteeFound, inviteeFound ? TradingManager::Instance()->GetPlayerTrade(i64Invitee).get() : nullptr, m_Parent->GetObjectID());
	const auto sendReply = [&]() {
		GameMessages::ServerTradeInitialReply reply;
		reply.target = m_Parent->GetObjectID();
		reply.i64Invitee = i64Invitee;
		reply.resultType = static_cast<int32_t>(result);
		if (inviteeFound && invitee->GetCharacter()) reply.wsName = GeneralUtils::UTF8ToUTF16(invitee->GetCharacter()->GetName());
		reply.Send(sysAddr);
	};
	if (result != eTradeInviteResult::INVITE_SENT) sendReply();

	if (result == eTradeInviteResult::INVITE_SENT) {
		character = invitee->GetCharacter();
		if (!character || !character->GetParentUser()) return true;

		if (character->HasPermission(ePermissionMap::RestrictedTradeAccess) || (restrictTradeOnMute && character->GetParentUser()->GetIsMuted())) {
			// Send a message to the player
			ChatPackets::SendSystemMessage(
				sysAddr,
				u"The character you are trying to trade with has restricted trade access."
			);

			return true;
		}

		LOG("Trade request to (%llu)", i64Invitee);

		const auto& trade = TradingManager::Instance()->GetPlayerTrade(m_Parent->GetObjectID());

		if (trade != nullptr) {
			if (!trade->IsParticipant(i64Invitee)) {
				TradingManager::Instance()->CancelTrade(m_Parent->GetObjectID(), trade->GetTradeId());

				TradingManager::Instance()->NewTrade(m_Parent->GetObjectID(), i64Invitee);
			}
		} else {
			TradingManager::Instance()->NewTrade(m_Parent->GetObjectID(), i64Invitee);
		}

		sendReply();

		GameMessages::ServerTradeInvite invite;
		invite.target = i64Invitee;
		invite.bNeedInvitePopUp = event.msg.bNeedInvitePopUp;
		invite.i64Requestor = m_Parent->GetObjectID();
		invite.wsName = GeneralUtils::UTF8ToUTF16(m_Parent->GetCharacter()->GetName());
		invite.Send(invitee->GetSystemAddress());
	}
	return true;
}

bool TradeComponent::MsgClientTradeUpdate(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeUpdate>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& msg = event.msg;
	LOG_DEBUG("Trade update from (%llu) -> (%llu), (%i)", m_Parent->GetObjectID(), msg.i64Currency, static_cast<uint32_t>(msg.inventoryMap.size()));

	std::vector<TradeItem> items{};
	for (const auto& entry : msg.inventoryMap) {
		items.push_back({ entry.key, entry.templateID, entry.count.value_or(0) });
	}

	// Only a player in a trade makes an offer
	const auto& trade = TradingManager::Instance()->GetPlayerTrade(m_Parent->GetObjectID());
	if (trade == nullptr) return false;

	const auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	if (!inventoryComponent) return false;

	// The LOT and the count the trade works with come from the items the player holds
	const auto resolvedItems = Trade::ResolveOffer(items, Trade::HeldIn(*inventoryComponent));

	if (!resolvedItems) {
		LOG("Trade update from (%llu) does not match the items they hold, ignoring it", m_Parent->GetObjectID());
		return false;
	}

	trade->SetCoins(m_Parent->GetObjectID(), msg.i64Currency);
	trade->SetItems(m_Parent->GetObjectID(), *resolvedItems);
	// Both clients take their accept back when an offer changes, so an accept only ever stands for the offers as they are
	trade->ResetAccepted();
	trade->SendUpdateToOther(m_Parent->GetObjectID());
	return true;
}

bool TradeComponent::MsgClientTradeCancel(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeCancel>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& trade = TradingManager::Instance()->GetPlayerTrade(m_Parent->GetObjectID());
	if (trade == nullptr) return false;

	LOG_DEBUG("Trade canceled from (%llu)", m_Parent->GetObjectID());
	TradingManager::Instance()->CancelTrade(m_Parent->GetObjectID(), trade->GetTradeId());
	return true;
}

bool TradeComponent::MsgClientTradeAccept(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeAccept>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	LOG_DEBUG("Trade accepted from (%llu) -> (%d)", m_Parent->GetObjectID(), event.msg.bFirst);

	const auto& trade = TradingManager::Instance()->GetPlayerTrade(m_Parent->GetObjectID());
	if (trade == nullptr) return false;

	trade->SetAccepted(m_Parent->GetObjectID(), event.msg.bFirst);
	return true;
}
