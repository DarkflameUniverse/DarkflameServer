#include "TradeComponent.h"
#include "PetControlComponent.h"

#include "BrickByBrick.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "EconomyLedger.h"
#include "Database.h"
#include "Item.h"
#include "ChatPackets.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "Logger.h"
#include "MissionComponent.h"
#include "ObjectIDManager.h"
#include "dServer.h"
#include "eMissionTaskType.h"
#include "TradeMessages.h"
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
	const auto* const petControl = inventory.GetParent()->GetComponent<PetControlComponent>();
	return [&inventory, petControl](const LWOOBJID itemId) -> std::optional<HeldTradeItem> {
		const auto* const item = inventory.FindItemById(itemId);
		if (!item) return std::nullopt;
		// The blueprint data sent for a stored model says it is approved (BlueprintMetadata), and the client goes
		// by that over the status the item itself carries
		const bool hasBlueprint = item->GetLot() == BrickBuiltModelLot
			&& BrickByBrick::ConfigObjectId(item->GetConfig(), u"blueprintid") != LWOOBJID_EMPTY;
		bool approved = hasBlueprint || IsApproved(item->GetLot(), item->GetConfig());
		// A pet item's sub key is its pet. The name's status is in the character's pets; one moderated since they
		// were loaded is only in pet_names yet.
		if (approved && item->GetSubKey() != LWOOBJID_EMPTY && petControl && petControl->IsPet(item->GetSubKey())) {
			approved = IsPetNameTradable(petControl->GetDatabasePet(item->GetSubKey()).moderationState);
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
	auto* const trade = player.GetComponent<TradeComponent>();
	if (!trade || !trade->IsTrading()) return;
	// the partner is told; the player who left is not in the world to be
	trade->CancelTrade(player.GetObjectID());
}

void TradeComponent::Shutdown() {
	// the partner is told; the player who left is not in the world to be
	CancelTrade(m_Parent->GetObjectID());
}

TradeComponent* TradeComponent::GetPartnerTrade() const {
	if (!IsTrading()) return nullptr;
	auto* const partner = Game::entityManager->GetEntity(m_Partner);
	auto* const partnerTrade = partner ? partner->GetComponent<TradeComponent>() : nullptr;
	if (!partnerTrade || partnerTrade->m_TradeId != m_TradeId) return nullptr;
	return partnerTrade;
}

void TradeComponent::BeginTrade(TradeComponent& invitee) {
	const LWOOBJID tradeId = ObjectIDManager::GenerateObjectID();
	ClearTrade();
	invitee.ClearTrade();
	m_Partner = invitee.m_Parent->GetObjectID();
	m_TradeId = tradeId;
	m_IsRequester = true;
	invitee.m_Partner = m_Parent->GetObjectID();
	invitee.m_TradeId = tradeId;
	invitee.m_IsRequester = false;

	LOG("Created new trade between (%llu) <-> (%llu)", m_Parent->GetObjectID(), m_Partner);
}

void TradeComponent::ClearTrade() {
	m_Partner = LWOOBJID_EMPTY;
	m_TradeId = LWOOBJID_EMPTY;
	m_IsRequester = false;
	m_Coins = 0;
	m_Items.clear();
	m_Accepted = false;
}

void TradeComponent::CancelTrade(const LWOOBJID canceller) {
	if (!IsTrading()) return;
	auto* const partner = GetPartnerTrade();

	// Every player that is in the world hears it, the one who asked for the trade first, except the one who cancelled
	// (a player who left is not in the world, and the other is told)
	auto* const requester = m_IsRequester ? this : partner;
	auto* const invitee = m_IsRequester ? partner : this;
	for (const auto* const side : { requester, invitee }) {
		if (!side) continue;
		const auto id = side->m_Parent->GetObjectID();
		if (id == canceller && canceller != LWOOBJID_EMPTY) continue;
		GameMessages::ServerTradeCancel cancel;
		cancel.target = id;
		cancel.Send(side->m_Parent->GetSystemAddress());
	}

	if (partner) partner->ClearTrade();
	ClearTrade();
}

void TradeComponent::SetAccepted(const bool bFirst) {
	auto* const partner = GetPartnerTrade();
	m_Accepted = !bFirst;

	LOG("Accepted from %s (%d), %s: (%d)", m_IsRequester ? "A" : "B", bFirst, m_IsRequester ? "B" : "A", partner && partner->m_Accepted);

	if (partner) {
		GameMessages::ServerTradeAccept accept;
		accept.target = m_Partner;
		accept.bFirst = bFirst;
		accept.Send(partner->m_Parent->GetSystemAddress());
	}

	if (!partner || !m_Accepted || !partner->m_Accepted) return;

	auto& requester = m_IsRequester ? *this : *partner;
	auto& invitee = m_IsRequester ? *partner : *this;

	// Both accepted: before anything is sent or moved, both sides are checked again against what they hold now.
	// A trade that no longer holds is ended for both and nothing changes hands.
	if (!requester.CanPerform(invitee)) {
		LOG("A trade between (%llu) <-> (%llu) no longer holds, cancelling it", requester.m_Parent->GetObjectID(), invitee.m_Parent->GetObjectID());
		requester.CancelTrade(LWOOBJID_EMPTY);
		return;
	}

	// Live told the players the trade was about to be performed (an empty ServerTradeUpdate with
	// bAboutToPerform); their clients show the trade as complete (LWOTradeComponent::SendMessage,
	// "SetTradeComplete")
	for (const auto* const side : { &requester, &invitee }) {
		GameMessages::ServerTradeUpdate aboutToPerform;
		aboutToPerform.target = side->m_Parent->GetObjectID();
		aboutToPerform.bAboutToPerform = true;
		aboutToPerform.Send(side->m_Parent->GetSystemAddress());
	}

	for (const auto* const side : { &invitee, &requester }) {
		GameMessages::ServerTradeAccept accept;
		accept.target = side->m_Parent->GetObjectID();
		accept.bFirst = false;
		accept.Send(side->m_Parent->GetSystemAddress());
	}

	requester.Perform(invitee);
	invitee.ClearTrade();
	requester.ClearTrade();
}

bool TradeComponent::CanPerform(const TradeComponent& partner) const {
	auto* const entityA = m_Parent;
	auto* const entityB = partner.m_Parent;

	auto* inventoryA = entityA->GetComponent<InventoryComponent>();
	auto* inventoryB = entityB->GetComponent<InventoryComponent>();
	auto* missionsA = entityA->GetComponent<MissionComponent>();
	auto* missionsB = entityB->GetComponent<MissionComponent>();
	auto* characterA = entityA->GetCharacter();
	auto* characterB = entityB->GetCharacter();

	const auto* const coinsA = entityA->GetComponent<CharacterComponent>();
	const auto* const coinsB = entityB->GetComponent<CharacterComponent>();

	if (inventoryA == nullptr || inventoryB == nullptr || characterA == nullptr || characterB == nullptr || missionsA == nullptr || missionsB == nullptr || coinsA == nullptr || coinsB == nullptr) return false;

	const auto& itemsA = m_Items;
	const auto& itemsB = partner.m_Items;

	// Both players have the coins asked of them
	const auto hasCoins = [](const CharacterComponent& player, const uint64_t coins) {
		return player.GetCoins() >= 0 && static_cast<uint64_t>(player.GetCoins()) >= coins;
	};
	if (!hasCoins(*coinsA, m_Coins) || !hasCoins(*coinsB, partner.m_Coins)) {
		LOG("Possible coin trade cheating attempt! Aborting trade.");
		return false;
	}

	// The inventories may have changed since the offers were made, so check the offers against them again: every
	// item is still held, as many of it as was offered, and still one the trade window takes
	if (ResolveOffer(itemsA, HeldIn(*inventoryA)) != itemsA || ResolveOffer(itemsB, HeldIn(*inventoryB)) != itemsB) {
		LOG("The items offered by %s and %s no longer match what they hold, aborting trade", characterA->GetName().c_str(), characterB->GetName().c_str());
		return false;
	}

	const auto stillHeld = [](const std::vector<TradeItem>& items, const InventoryComponent& inventory, const Character& character) {
		for (const auto& tradeItem : items) {
			const auto* const item = inventory.FindItemById(tradeItem.itemId);
			if (!item || item->GetCount() < tradeItem.itemCount) {
				LOG("Possible cheating attempt from %s in trading due to an item not being available, aborting trade", character.GetName().c_str());
				return false;
			}
		}
		return true;
	};
	if (!stillHeld(itemsA, *inventoryA, *characterA) || !stillHeld(itemsB, *inventoryB, *characterB)) return false;

	// And each player has room for what they get, once what they give is gone (an item that has no room is lost)
	const auto lotsOf = [](const std::vector<TradeItem>& items) {
		std::vector<std::pair<LOT, uint32_t>> lots;
		for (const auto& item : items) lots.emplace_back(item.itemLot, item.itemCount);
		return lots;
	};
	if (!inventoryA->CanAddItems(lotsOf(itemsB), lotsOf(itemsA), {}) || !inventoryB->CanAddItems(lotsOf(itemsA), lotsOf(itemsB), {})) {
		LOG("A player has no room for the items of the trade between %s and %s, aborting trade", characterA->GetName().c_str(), characterB->GetName().c_str());
		return false;
	}

	return true;
}

void TradeComponent::Perform(TradeComponent& partner) {
	// Nothing is moved unless the whole trade holds
	if (!CanPerform(partner)) return;

	auto* inventoryA = m_Parent->GetComponent<InventoryComponent>();
	auto* inventoryB = partner.m_Parent->GetComponent<InventoryComponent>();
	auto* missionsA = m_Parent->GetComponent<MissionComponent>();
	auto* missionsB = partner.m_Parent->GetComponent<MissionComponent>();
	auto* characterA = m_Parent->GetCharacter();
	auto* characterB = partner.m_Parent->GetCharacter();
	const auto coinsA = m_Coins;
	const auto coinsB = partner.m_Coins;

	// Now actually do the trade. Nothing is created or destroyed, so the economy ledger records transfers instead.
	EconomyLedger::ScopedItemTransfer transfer;
	auto* const playerA = m_Parent->GetComponent<CharacterComponent>();
	auto* const playerB = partner.m_Parent->GetComponent<CharacterComponent>();
	// (each offer is no more than its player's coins, checked above)
	playerA->AddCoins(static_cast<int64_t>(coinsB) - static_cast<int64_t>(coinsA), eLootSourceType::TRADE, CoinSource::Trade(m_TradeId));
	playerB->AddCoins(static_cast<int64_t>(coinsA) - static_cast<int64_t>(coinsB), eLootSourceType::TRADE, CoinSource::Trade(m_TradeId));

	const auto zone = Game::server ? Game::server->GetZoneID() : 0;
	const auto recordCoins = [zone](const uint64_t coins, const LWOOBJID from, const LWOOBJID to) {
		if (coins == 0) return;
		EconomyLedger::RecordTransfer({ .method = IEconomyLedger::eTransferMethod::TRADE, .coins = static_cast<int64_t>(coins),
			.fromCharacter = from, .toCharacter = to, .zone = zone });
	};
	recordCoins(coinsA, characterA->GetID(), characterB->GetID());
	recordCoins(coinsB, characterB->GetID(), characterA->GetID());

	// Every offered item is taken from both players before any is given, so what a player gives makes room for what
	// they get (CanPerform counted it that way) and nothing is given into a full inventory
	struct TakenItem {
		LWOOBJID itemId;
		LOT lot;
		uint32_t count;
		bool whole;
		LwoNameValue config;
		LWOOBJID subKey;
		bool bound;
	};
	const auto takeItems = [](const std::vector<TradeItem>& items, InventoryComponent& from, MissionComponent& fromMissions) {
		std::vector<TakenItem> taken;
		for (const auto& tradeItem : items) {
			auto* itemToRemove = from.FindItemById(tradeItem.itemId);
			if (!itemToRemove || itemToRemove->GetCount() < tradeItem.itemCount) continue;

			// A whole item keeps its data (subkey, config) but gets a new object id, as upstream: reusing the id would
			// leave two objects with one id if the server stopped between the two players' saves. A stack merges into
			// the other player's stack. new_item_id records where the items ended up, so the chain can be followed.
			const bool whole = itemToRemove->GetCount() == tradeItem.itemCount;
			// Taking the whole stack removes the item, so read it first
			taken.push_back({ tradeItem.itemId, itemToRemove->GetLot(), tradeItem.itemCount, whole,
				whole ? itemToRemove->GetConfig() : LwoNameValue{}, whole ? itemToRemove->GetSubKey() : LWOOBJID_EMPTY,
				whole && itemToRemove->GetBound() });
			itemToRemove->SetCount(itemToRemove->GetCount() - tradeItem.itemCount);
			fromMissions.Progress(eMissionTaskType::GATHER, taken.back().lot, LWOOBJID_EMPTY, "", -static_cast<int32_t>(tradeItem.itemCount));
		}
		return taken;
	};
	const auto tradeId = m_TradeId;
	const auto giveItems = [zone, tradeId](const std::vector<TakenItem>& items, InventoryComponent& to, const LWOOBJID fromCharacter, const LWOOBJID toCharacter) {
		for (const auto& item : items) {
			// Live sent the trade's ID with the traded items
			ReceiveItemOptions options{};
			options.metrics.transactionId = tradeId;
			const auto received = to.ReceiveItem(LWOOBJID_EMPTY, item.lot, item.count, eLootSourceType::TRADE, item.config, item.subKey, item.bound, options);

			EconomyLedger::RecordTransfer({ .method = IEconomyLedger::eTransferMethod::TRADE, .itemId = item.itemId, .newItemId = received.id,
				.lot = item.lot, .count = item.count, .fromCharacter = fromCharacter, .toCharacter = toCharacter, .zone = zone,
				.merged = received.merged });
		}
	};
	const auto takenA = takeItems(m_Items, *inventoryA, *missionsA);
	const auto takenB = takeItems(partner.m_Items, *inventoryB, *missionsB);
	giveItems(takenA, *inventoryB, characterA->GetID(), characterB->GetID());
	giveItems(takenB, *inventoryA, characterB->GetID(), characterA->GetID());

	characterA->SaveXMLToDatabase();
	characterB->SaveXMLToDatabase();
}

void TradeComponent::SendUpdateToPartner() const {
	LOG("Attempting to send trade update");

	auto* const partner = GetPartnerTrade();
	if (!partner) return;

	auto* inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	if (inventoryComponent == nullptr) return;

	for (const auto& tradeItem : m_Items) {
		auto* item = inventoryComponent->FindItemById(tradeItem.itemId);
		if (item == nullptr) return;
		if (tradeItem.itemCount > item->GetCount()) return;
	}

	LOG("Sending trade update");

	GameMessages::ServerTradeUpdate update;
	update.target = m_Partner;
	update.i64Currency = m_Coins;
	for (const auto& item : m_Items) {
		GameMessages::TradeItemEntry entry;
		entry.key = item.itemId;
		entry.itemID = item.itemId;
		entry.templateID = item.itemLot;
		entry.count = item.itemCount; // the count is always written, even when it is 1
		update.inventoryMap.push_back(entry);
	}
	update.Send(partner->m_Parent->GetSystemAddress());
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
	auto* const inviteeTrade = invitee ? invitee->GetComponent<TradeComponent>() : nullptr;
	const bool inviteeFound = invitee != nullptr && invitee->IsPlayer() && inviteeTrade != nullptr;

	// Live told the requester what became of the request (ServerTradeInitialReply), also when the request
	// accepts an invitation
	const auto result = InviteResult(inviteeFound, inviteeFound ? inviteeTrade->GetPartner() : LWOOBJID_EMPTY, m_Parent->GetObjectID());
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

		// A request to the player this one already trades with keeps that trade (it accepts the invitation); a request
		// to anyone else ends the trade the player was in
		if (m_Partner != i64Invitee) {
			CancelTrade(m_Parent->GetObjectID());
			BeginTrade(*inviteeTrade);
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
	if (!IsTrading()) return false;
	// A partner who is no longer in the world ends the trade
	if (!GetPartnerTrade()) {
		CancelTrade(LWOOBJID_EMPTY);
		return false;
	}

	const auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	if (!inventoryComponent) return false;

	// The LOT and the count the trade works with come from the items the player holds
	const auto resolvedItems = ResolveOffer(items, HeldIn(*inventoryComponent));

	if (!resolvedItems) {
		LOG("Trade update from (%llu) does not match the items they hold, ignoring it", m_Parent->GetObjectID());
		return false;
	}

	m_Coins = msg.i64Currency;
	m_Items = *resolvedItems;
	// Both clients take their accept back when an offer changes, so an accept only ever stands for the offers as they are
	m_Accepted = false;
	if (auto* const partner = GetPartnerTrade()) partner->m_Accepted = false;
	SendUpdateToPartner();
	return true;
}

bool TradeComponent::MsgClientTradeCancel(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeCancel>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	if (!IsTrading()) return false;

	LOG_DEBUG("Trade canceled from (%llu)", m_Parent->GetObjectID());
	CancelTrade(m_Parent->GetObjectID());
	return true;
}

bool TradeComponent::MsgClientTradeAccept(GameMessages::NetGameMsgEvent<GameMessages::ClientTradeAccept>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	LOG_DEBUG("Trade accepted from (%llu) -> (%d)", m_Parent->GetObjectID(), event.msg.bFirst);

	if (!IsTrading()) return false;
	// A partner who is no longer in the world ends the trade
	if (!GetPartnerTrade()) {
		CancelTrade(LWOOBJID_EMPTY);
		return false;
	}

	SetAccepted(event.msg.bFirst);
	return true;
}
