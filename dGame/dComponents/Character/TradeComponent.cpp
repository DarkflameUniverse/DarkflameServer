#include "TradeComponent.h"

#include "BrickByBrick.h"
#include "Character.h"
#include "Database.h"
#include "Item.h"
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

#include <algorithm>
#include <set>

TradeComponent::TradeComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&TradeComponent::MsgClientTradeRequest);
	RegisterMsg(&TradeComponent::MsgClientTradeUpdate);
	RegisterMsg(&TradeComponent::MsgClientTradeCancel);
	RegisterMsg(&TradeComponent::MsgClientTradeAccept);
}

std::optional<std::vector<TradeItem>> TradeComponent::ResolveOffer(
	const std::vector<TradeItem>& offered,
	const std::function<std::optional<HeldTradeItem>(LWOOBJID)>& findHeld) {
	std::vector<TradeItem> resolved;
	resolved.reserve(offered.size());
	std::set<LWOOBJID> seen;

	if (offered.size() > MaxOfferedItems) return std::nullopt;

	for (const auto& tradeItem : offered) {
		// The client keeps its offer by item ID, so an item is only ever in it once
		if (tradeItem.itemCount == 0 || !seen.insert(tradeItem.itemId).second) return std::nullopt;

		const auto held = findHeld(tradeItem.itemId);
		if (!held || held->count == 0 || held->bound || held->equipped || !held->deletable || !held->approved) return std::nullopt;

		resolved.push_back({ tradeItem.itemId, held->lot, std::min(tradeItem.itemCount, held->count) });
	}

	return resolved;
}

std::function<std::optional<HeldTradeItem>(LWOOBJID)> TradeComponent::HeldIn(const InventoryComponent& inventory) {
	return [&inventory](const LWOOBJID itemId) -> std::optional<HeldTradeItem> {
		const auto* const item = inventory.FindItemById(itemId);
		if (!item) return std::nullopt;
		// The blueprint data sent for a stored model says it is approved (BlueprintMetadata), and the client goes
		// by that over the status the item itself carries
		const bool hasBlueprint = item->GetLot() == BrickBuiltModelLot
			&& BrickByBrick::ConfigObjectId(item->GetConfig(), u"blueprintid") != LWOOBJID_EMPTY;
		bool approved = hasBlueprint || IsApproved(item->GetLot(), item->GetConfig());
		// A pet item's sub key is its pet. The name's status is in the character's pets; one moderated since they
		// were loaded is only in pet_names yet.
		if (approved && item->GetSubKey() != LWOOBJID_EMPTY && inventory.IsPet(item->GetSubKey())) {
			approved = IsPetNameTradable(inventory.GetDatabasePet(item->GetSubKey()).moderationState);
			if (!approved) {
				const auto moderated = Database::Get()->GetPetNameInfo(item->GetSubKey());
				approved = moderated && IsPetNameTradable(moderated->approvalStatus);
			}
		}
		return HeldTradeItem{
			item->GetLot(), item->GetCount(), item->GetBound(), item->IsEquipped(),
			inventory.CanDelete(*item), approved
		};
	};
}

bool TradeComponent::IsApproved(const LOT lot, const LwoNameValue& config) {
	if (lot != BrickBuiltModelLot) return true;

	const auto status = config.find(u"userModelMod");
	if (status == config.end() || status->second->GetValueType() != eLDFType::LDF_TYPE_S32) return false;

	return static_cast<const LDFData<int32_t>*>(status->second.get())->GetValue() == ApprovedModerationStatus;
}

bool TradeComponent::IsPetNameTradable(const int32_t moderationStatus) {
	// As the client fills in a pet's details for its windows (moderated 1)
	return moderationStatus == 0 || moderationStatus == 2 || moderationStatus == 5;
}

eTradeInviteResult TradeComponent::InviteResult(const bool inviteeFound, const LWOOBJID inviteePartner, const LWOOBJID requester) {
	if (!inviteeFound) return eTradeInviteResult::NOT_FOUND;
	if (inviteePartner != LWOOBJID_EMPTY && inviteePartner != requester) return eTradeInviteResult::ALREADY_TRADING;
	return eTradeInviteResult::INVITE_SENT;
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
	LWOOBJID inviteePartner = LWOOBJID_EMPTY;
	if (inviteeFound) {
		if (const auto& inviteeTrade = TradingManager::Instance()->GetPlayerTrade(i64Invitee)) {
			inviteePartner = inviteeTrade->GetParticipantA() == i64Invitee ? inviteeTrade->GetParticipantB() : inviteeTrade->GetParticipantA();
		}
	}
	const auto result = InviteResult(inviteeFound, inviteePartner, m_Parent->GetObjectID());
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
	const auto resolvedItems = ResolveOffer(items, HeldIn(*inventoryComponent));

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
