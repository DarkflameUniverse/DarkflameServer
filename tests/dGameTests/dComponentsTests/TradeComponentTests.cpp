#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "TradeComponent.h"
#include "eReplicaComponentType.h"

// The player's trade component: the client's own player has it (type 94), and nothing of it is in a construction
class TradeComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(TradeComponentTests, TheComponentIsTheClientsTypeAndSendsNothing) {
	EXPECT_EQ(static_cast<uint32_t>(TradeComponent::ComponentType), 94u);

	Entity player(0x1000000000000001LL, info);
	auto* const trade = player.AddComponent<TradeComponent>(-1);
	EXPECT_EQ(player.GetComponent<TradeComponent>(), trade);

	RakNet::BitStream bitStream;
	trade->Serialize(bitStream, true);
	EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 0u);
}

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "MissionMessages.h"
#include "MissionComponent.h"
#include "SimplePhysicsComponent.h"
#include "TradeMessages.h"
#include "Database.h"
#include "User.h"
#include "eItemType.h"
#include "tinyxml2.h"

#include <set>

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Every character has a saved xml with a character element, so it has its object id (the save itself is not under test)
	class TradeDatabase : public TestSQLDatabase {
	public:
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ "<obj v=\"1\"><char cc=\"0\"/></obj>", 1 }; }
		bool SaveCharacterXml(const LWOOBJID, const std::string_view, const uint64_t) override { return true; }
	};
}

// Two players trading. Each player's trade component holds their own side of the trade, and each player's messages
// go to their own trade component.
class TradeReceivedTests : public GameDependenciesTest {
protected:
	// the players' object ids (a character's id with the character bit)
	LWOOBJID A{};
	LWOOBJID B{};
	LWOOBJID C{};
	static constexpr LOT SWORD = 1002;
	static constexpr LOT BRICK = 1001;
	// an item that goes to the items inventory, which does not grow
	static constexpr LOT HAT = 1003;

	struct Player {
		std::unique_ptr<User> user;
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
		InventoryComponent* inventory{};
	};
	Player a, b, c;
	LWOOBJID nextId = 0x7000;

	void SetUp() override {
		SetUpDependencies();
		Database::_setDatabase(new TradeDatabase());
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		RegisterLot(SWORD, 1);
		RegisterLot(BRICK, 999);
		RegisterLot(HAT, 1, eItemType::HAT);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(1, 0);
		A = Make(a, 1);
		B = Make(b, 2);
		C = Make(c, 3);
	}

	void TearDown() override {
		for (auto* const p : { &a, &b, &c }) {
			if (p->entity) {
				p->entity->GetComponent<TradeComponent>()->Preshutdown();
				Game::entityManager->_removeEntity(p->entity->GetObjectID());
				p->entity->SetCharacter(nullptr);
				p->entity.reset();
			}
			p->character.reset();
			p->user.reset();
		}
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const int32_t stackSize, const eItemType itemType = eItemType::UNKNOWN) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = stackSize;
		if (itemType != eItemType::UNKNOWN) component.itemType = static_cast<uint32_t>(itemType);
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	LWOOBJID Make(Player& p, const LWOOBJID characterId) {
		info.lot = 1;
		p.user = std::make_unique<User>(ClientAddress(), "player", "key");
		p.character = std::make_unique<Character>(characterId, p.user.get());
		p.character->UpdateFromDatabase();
		const auto id = p.character->GetObjectID();
		p.entity = std::make_unique<Entity>(id, info);
		p.inventory = p.entity->AddComponent<InventoryComponent>(-1);
		p.entity->SetCharacter(p.character.get());
		p.character->SetEntity(p.entity.get());
		p.entity->AddComponent<MissionComponent>(-1);
		p.entity->AddComponent<CharacterComponent>(-1, p.character.get(), ClientAddress())->InitializeStatisticsFromString("");
		p.entity->AddComponent<SimplePhysicsComponent>(-1);
		p.entity->AddComponent<TradeComponent>(-1);
		Game::entityManager->_addEntity(p.entity.get());
		return id;
	}

	Item* Give(Player& p, const LOT lot, const uint32_t count = 1, const eInventoryType type = eInventoryType::ITEMS) {
		const auto slot = static_cast<uint32_t>(p.inventory->GetInventory(type)->GetItems().size());
		return new Item(nextId++, lot, p.inventory->GetInventory(type), slot, count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	template<typename Msg>
	bool Deliver(Msg msg, Player& target, Entity* const sender) {
		msg.target = target.entity->GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.entity->HandleMsg(event);
	}

	Player& Of(const LWOOBJID id) { return id == A ? a : id == B ? b : c; }
	TradeComponent* TradeOf(const LWOOBJID id) { return Of(id).entity->GetComponent<TradeComponent>(); }

	// Two players in a trade: x asks y (an invitation is a trade from the request on)
	void Begin(const LWOOBJID x, const LWOOBJID y) {
		GameMessages::ClientTradeRequest request;
		request.i64Invitee = y;
		Capture([&] { EXPECT_TRUE(Deliver(request, Of(x), Of(x).entity.get())); });
		ASSERT_EQ(TradeOf(x)->GetPartner(), y);
		ASSERT_EQ(TradeOf(y)->GetPartner(), x);
	}

	GameMessages::ClientTradeUpdate Offer(const uint64_t coins, const std::vector<std::pair<Item*, uint32_t>>& items) {
		GameMessages::ClientTradeUpdate update;
		update.i64Currency = coins;
		for (const auto& [item, count] : items) {
			GameMessages::TradeItemEntry entry;
			entry.key = item->GetId();
			entry.itemID = item->GetId();
			entry.templateID = item->GetLot();
			entry.count = count;
			update.inventoryMap.push_back(entry);
		}
		return update;
	}

	void Accept(Player& p, const bool first) {
		GameMessages::ClientTradeAccept accept;
		accept.bFirst = first;
		Deliver(accept, p, p.entity.get());
	}

	// both players' first accept, then both final accepts
	void BothAccept() {
		Accept(a, true);
		Accept(b, true);
		Accept(a, false);
		Accept(b, false);
	}

	bool Holds(Player& p, const LOT lot, const uint32_t count) { return p.inventory->GetLotCount(lot) == count; }
	bool InTrade(const LWOOBJID id) { return TradeOf(id)->IsTrading(); }

	// What A and B hold together: their coins, and the count of each LOT in all their inventories. A trade, done or
	// not, never changes it.
	struct Totals {
		int64_t coins{};
		uint32_t swords{};
		uint32_t bricks{};
		bool operator==(const Totals&) const = default;
	};
	Totals Together() {
		return { a.entity->GetComponent<CharacterComponent>()->GetCoins() + b.entity->GetComponent<CharacterComponent>()->GetCoins(),
			a.inventory->GetLotCount(SWORD) + b.inventory->GetLotCount(SWORD),
			a.inventory->GetLotCount(BRICK) + b.inventory->GetLotCount(BRICK) };
	}
};

// A player sends a trade message to their own player only
TEST_F(TradeReceivedTests, TheTradeMessagesAreHeardOnlyFromThePlayerTheyAreFor) {
	Begin(A, B);
	auto* const sword = Give(a, SWORD);
	const auto offer = Offer(100, { { sword, 1 } });
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = true;
	GameMessages::ClientTradeCancel cancel;

	// another player addressing A, an address with no player: nothing is taken
	auto sent = Capture([&] {
		for (auto* const sender : { b.entity.get(), static_cast<Entity*>(nullptr) }) {
			EXPECT_FALSE(Deliver(offer, a, sender));
			EXPECT_FALSE(Deliver(accept, a, sender));
			EXPECT_FALSE(Deliver(cancel, a, sender));
		}
	});
	EXPECT_TRUE(sent.empty());
	EXPECT_TRUE(InTrade(A));
	EXPECT_FALSE(TradeOf(A)->GetAccepted());

	// A's own
	EXPECT_TRUE(Deliver(offer, a, a.entity.get()));
	sent = Capture([&] { EXPECT_TRUE(Deliver(accept, a, a.entity.get())); });
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeAccept>(sent).size(), 1u); // B hears it
	sent = Capture([&] { EXPECT_TRUE(Deliver(cancel, a, a.entity.get())); });
	EXPECT_FALSE(SentGameMessages<GameMessages::ServerTradeCancel>(sent).empty());
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
}

// Only a player in a trade makes an offer, accepts or cancels
TEST_F(TradeReceivedTests, APlayerNotInATradeHasNothingToOfferAcceptOrCancel) {
	Begin(A, B);
	auto* const sword = Give(c, SWORD);
	GameMessages::ClientTradeAccept accept;
	GameMessages::ClientTradeCancel cancel;
	EXPECT_FALSE(Deliver(Offer(0, { { sword, 1 } }), c, c.entity.get()));
	EXPECT_FALSE(Deliver(accept, c, c.entity.get()));
	EXPECT_FALSE(Deliver(cancel, c, c.entity.get()));
	EXPECT_TRUE(InTrade(A));
	EXPECT_FALSE(InTrade(C));
}

// An offer is made of what the player holds
TEST_F(TradeReceivedTests, AnOfferOfItemsThePlayerDoesNotHoldIsNotKept) {
	Begin(A, B);
	auto* const theirs = Give(b, SWORD);
	EXPECT_FALSE(Deliver(Offer(0, { { theirs, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(TradeOf(A)->GetAccepted() == false);
}

// A trade that both accept moves the offered coins and items, and the items get new ids
TEST_F(TradeReceivedTests, AnAcceptedTradeMovesWhatWasOffered) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	b.entity->GetComponent<CharacterComponent>()->SetCoins(50, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	const auto swordId = sword->GetId();
	auto* const bricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(200, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bricks, 4 } }), b, b.entity.get()));
	const auto before = Together();
	BothAccept();

	EXPECT_EQ(Together(), before);
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 300);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 250);
	EXPECT_TRUE(Holds(a, SWORD, 0));
	EXPECT_TRUE(Holds(b, SWORD, 1));
	EXPECT_EQ(b.inventory->FindItemById(swordId), nullptr); // a new object id, as live
	EXPECT_TRUE(Holds(a, BRICK, 4));
	EXPECT_TRUE(Holds(b, BRICK, 6));
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
}

// A player receiving more coins than they can hold (cm) keeps what fits; the giver still gives the coins offered
TEST_F(TradeReceivedTests, CoinsPastTheMostAreLost) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	tinyxml2::XMLDocument doc;
	doc.Parse(R"(<obj v="1"><mf/><char cc="50" cm="100"/></obj>)");
	b.entity->GetComponent<CharacterComponent>()->LoadFromSaveData(doc);
	EXPECT_TRUE(Deliver(Offer(200, {}), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, {}), b, b.entity.get()));
	BothAccept();
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 300);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 100);
	EXPECT_FALSE(InTrade(A));
}

// What a player offered is checked again when both have accepted: a trade that no longer holds is ended for both
TEST_F(TradeReceivedTests, TheOffersAreCheckedAgainWhenBothAccept) {
	// coins spent after the offer
	{
		Begin(A, B);
		a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
		auto* const sword = Give(a, SWORD);
		EXPECT_TRUE(Deliver(Offer(400, { { sword, 1 } }), a, a.entity.get()));
		EXPECT_TRUE(Deliver(Offer(0, {}), b, b.entity.get()));
		Accept(a, true);
		Accept(b, true);
		a.entity->GetComponent<CharacterComponent>()->SetCoins(100, eLootSourceType::NONE);
		auto sent = Capture([&] { Accept(a, false); Accept(b, false); });
		EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeCancel>(sent).size(), 2u);
		EXPECT_TRUE(SentGameMessages<GameMessages::ServerTradeUpdate>(sent).empty()); // never told it was being performed
		EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 100);
		EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 0);
		EXPECT_TRUE(Holds(a, SWORD, 1));
		EXPECT_FALSE(InTrade(A));
		sword->RemoveFromInventory();
	}
	// an item spent after the offer
	{
		Begin(A, B);
		auto* const bricks = Give(a, BRICK, 5);
		auto* const sword = Give(a, SWORD);
		EXPECT_TRUE(Deliver(Offer(0, { { bricks, 5 }, { sword, 1 } }), a, a.entity.get()));
		Accept(a, true);
		Accept(b, true);
		bricks->SetCount(2);
		auto sent = Capture([&] { Accept(a, false); Accept(b, false); });
		EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeCancel>(sent).size(), 2u);
		EXPECT_TRUE(Holds(a, BRICK, 2));
		EXPECT_TRUE(Holds(a, SWORD, 1));
		EXPECT_TRUE(Holds(b, SWORD, 0));
		EXPECT_TRUE(Holds(b, BRICK, 0));
		EXPECT_FALSE(InTrade(A));
	}
}

// What the other player cannot hold is not moved: nothing is lost
TEST_F(TradeReceivedTests, ATradeToAPlayerWithNoRoomMovesNothing) {
	Begin(A, B);
	auto* const sword = Give(a, SWORD, 1, Inventory::FindInventoryTypeForLot(SWORD));
	EXPECT_TRUE(Deliver(Offer(0, { { sword, 1 } }), a, a.entity.get()));
	// B's inventory for the item is full
	const auto type = Inventory::FindInventoryTypeForLot(SWORD);
	auto* const items = b.inventory->GetInventory(type);
	for (uint32_t i = 0; i < items->GetSize(); i++) Give(b, SWORD, 1, type);
	BothAccept();
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, SWORD, items->GetSize()));
	EXPECT_FALSE(InTrade(A));
}

// A player who leaves ends their trade; their partner is told and nothing changes hands
TEST_F(TradeReceivedTests, APlayerLeavingMidTradeEndsItWithNothingMoved) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	b.entity->GetComponent<CharacterComponent>()->SetCoins(50, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	auto* const bricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(200, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bricks, 4 } }), b, b.entity.get()));
	Accept(a, true);
	Accept(b, true);
	Accept(a, false);
	const auto before = Together();

	// B disconnects before their final accept
	auto sent = Capture([&] { b.entity->GetComponent<TradeComponent>()->Preshutdown(); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, A); // only A is left to be told
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 500);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 50);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, BRICK, 10));
	EXPECT_TRUE(Holds(b, SWORD, 0));
	EXPECT_EQ(Together(), before);

	// A's final accept after that finds no trade
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	EXPECT_FALSE(Deliver(accept, a, a.entity.get()));
	EXPECT_TRUE(Holds(a, SWORD, 1));
}

// A player's object destroyed mid-trade (a disconnect or a zone change): the partner is told once, nothing moves, and
// the partner is free again
TEST_F(TradeReceivedTests, ADestroyedPlayerEndsTheTradeWithNothingMoved) {
	Begin(A, B);
	auto* const sword = Give(a, SWORD);
	auto* const bricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(0, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bricks, 4 } }), b, b.entity.get()));
	Accept(a, true);
	Accept(b, true);
	const auto sent = Capture([&] {
		Game::entityManager->_removeEntity(B);
		b.entity.reset();
	});
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, A);
	EXPECT_FALSE(InTrade(A));
	EXPECT_TRUE(Holds(a, SWORD, 1));
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	EXPECT_FALSE(Deliver(accept, a, a.entity.get()));
	EXPECT_TRUE(Holds(a, SWORD, 1));
}

// A player who leaves a trade that was only invited is not left holding the other in it
TEST_F(TradeReceivedTests, APlayerLeavingBeforeTheInvitationIsAnsweredFreesTheOther) {
	Begin(A, B);
	auto sent = Capture([&] { a.entity->GetComponent<TradeComponent>()->Preshutdown(); });
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeCancel>(sent).size(), 1u);
	EXPECT_FALSE(InTrade(B));
	// a player not in a trade leaving does nothing
	sent = Capture([&] { c.entity->GetComponent<TradeComponent>()->Preshutdown(); });
	EXPECT_TRUE(sent.empty());
}

// A request is for another player, from the player themselves
TEST_F(TradeReceivedTests, ATradeRequestIsForAnotherPlayerFromThePlayerThemselves) {
	GameMessages::ClientTradeRequest request;
	request.i64Invitee = B;
	EXPECT_FALSE(Deliver(request, a, b.entity.get()));
	EXPECT_FALSE(Deliver(request, a, nullptr));
	EXPECT_FALSE(InTrade(A));

	// to themselves: no trade is made
	request.i64Invitee = A;
	auto sent = Capture([&] { Deliver(request, a, a.entity.get()); });
	EXPECT_FALSE(InTrade(A));
	const auto replies = SentGameMessages<GameMessages::ServerTradeInitialReply>(sent);
	ASSERT_EQ(replies.size(), 1u);
	EXPECT_EQ(replies[0].resultType, static_cast<int32_t>(eTradeInviteResult::NOT_FOUND));

	// to another player
	request.i64Invitee = B;
	sent = Capture([&] { EXPECT_TRUE(Deliver(request, a, a.entity.get())); });
	EXPECT_TRUE(InTrade(A));
	EXPECT_TRUE(InTrade(B));
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeInvite>(sent).size(), 1u);
}

// Coins and items both ways, every item a new object: what one gives, the other gets
TEST_F(TradeReceivedTests, ATradeBothWaysMovesCoinsAndItemsWithNewIds) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(1000, eLootSourceType::NONE);
	b.entity->GetComponent<CharacterComponent>()->SetCoins(700, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	auto* const aBricks = Give(a, BRICK, 3, Inventory::FindInventoryTypeForLot(BRICK));
	auto* const bSword = Give(b, SWORD);
	auto* const bBricks = Give(b, BRICK, 20, Inventory::FindInventoryTypeForLot(BRICK));
	const std::set<LWOOBJID> oldIds = { sword->GetId(), aBricks->GetId(), bSword->GetId(), bBricks->GetId() };
	// (the tests' object IDs repeat, so each inventory gets one new object: the bricks merge into the stacks held)
	EXPECT_TRUE(Deliver(Offer(250, { { sword, 1 }, { aBricks, 2 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(100, { { bSword, 1 }, { bBricks, 5 } }), b, b.entity.get()));
	const auto before = Together();
	auto sent = Capture([&] { BothAccept(); });

	EXPECT_EQ(Together(), before);
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 850);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 850);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, SWORD, 1));
	EXPECT_TRUE(Holds(a, BRICK, 6));
	EXPECT_TRUE(Holds(b, BRICK, 17));
	// the swords each player now holds are new objects
	for (auto* const p : { &a, &b }) {
		for (const auto& [id, item] : p->inventory->GetInventory(Inventory::FindInventoryTypeForLot(SWORD))->GetItems()) {
			if (item->GetLot() == SWORD) EXPECT_FALSE(oldIds.contains(id));
		}
	}
	// both are told it is about to be performed, then hear the final accepts; no cancel
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeUpdate>(sent).size(), 2u);
	EXPECT_TRUE(SentGameMessages<GameMessages::ServerTradeCancel>(sent).empty());
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
}

// A player with a full inventory who gives an item for one gets it: what they give is taken before anything is given
// (an item with data needs a free slot of its own)
TEST_F(TradeReceivedTests, AFullInventoryTradesAnItemForAnItem) {
	Begin(A, B);
	const auto type = Inventory::FindInventoryTypeForLot(HAT);
	ASSERT_EQ(type, eInventoryType::ITEMS);
	LwoNameValue config;
	config.Insert<int32_t>(u"tradeTest", 7);
	auto* const hat = new Item(nextId++, HAT, a.inventory->GetInventory(type), 0, 1, false, config, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	auto* const items = b.inventory->GetInventory(type);
	while (items->GetItems().size() < items->GetSize()) Give(b, HAT, 1, type);
	auto* const bHat = items->GetItems().begin()->second;
	const auto hatId = hat->GetId();
	EXPECT_TRUE(Deliver(Offer(0, { { hat, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bHat, 1 } }), b, b.entity.get()));
	const auto total = a.inventory->GetLotCount(HAT) + b.inventory->GetLotCount(HAT);
	const auto bHeld = b.inventory->GetLotCount(HAT);
	BothAccept();

	EXPECT_EQ(a.inventory->GetLotCount(HAT) + b.inventory->GetLotCount(HAT), total);
	EXPECT_TRUE(Holds(a, HAT, 1));
	EXPECT_TRUE(Holds(b, HAT, bHeld));
	EXPECT_EQ(a.inventory->FindItemById(hatId), nullptr);
	// the item kept its data
	bool kept = false;
	for (const auto& [id, item] : items->GetItems()) {
		if (item->GetConfig().find(u"tradeTest") != item->GetConfig().end()) kept = true;
	}
	EXPECT_TRUE(kept);
	EXPECT_FALSE(InTrade(A));
}

// An offered item used up (gone from the inventory) before the final accepts: nothing changes hands
TEST_F(TradeReceivedTests, AnOfferedItemGoneBeforeTheAcceptsMovesNothing) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(300, eLootSourceType::NONE);
	b.entity->GetComponent<CharacterComponent>()->SetCoins(300, eLootSourceType::NONE);
	auto* const bricks = Give(a, BRICK, 5);
	auto* const bSword = Give(b, SWORD);
	EXPECT_TRUE(Deliver(Offer(100, { { bricks, 5 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(100, { { bSword, 1 } }), b, b.entity.get()));
	Accept(a, true);
	Accept(b, true);
	bricks->SetCount(0); // used: the item is gone
	const auto before = Together();
	auto sent = Capture([&] { Accept(a, false); Accept(b, false); });
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeCancel>(sent).size(), 2u);
	EXPECT_EQ(Together(), before);
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 300);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 300);
	EXPECT_TRUE(Holds(b, SWORD, 1));
	EXPECT_TRUE(Holds(a, SWORD, 0));
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
}

// Both sides no longer hold their offers: both are told, nothing changes hands
TEST_F(TradeReceivedTests, BothSidesFailingMovesNothing) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	auto* const aSword = Give(a, SWORD);
	auto* const bBricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(400, { { aSword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bBricks, 10 } }), b, b.entity.get()));
	Accept(a, true);
	Accept(b, true);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(10, eLootSourceType::NONE); // A spent the coins
	bBricks->SetCount(4); // B used some bricks
	const auto before = Together();
	auto sent = Capture([&] { Accept(a, false); Accept(b, false); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 2u);
	EXPECT_EQ(cancelled[0].target, A); // the player who asked hears it first
	EXPECT_EQ(cancelled[1].target, B);
	EXPECT_EQ(Together(), before);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, BRICK, 4));
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
}

// A final accept sent twice does not perform the trade alone, and a trade is performed once
TEST_F(TradeReceivedTests, ADoubleAcceptPerformsTheTradeOnce) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	EXPECT_TRUE(Deliver(Offer(200, { { sword, 1 } }), a, a.entity.get()));
	const auto before = Together();
	Accept(a, true);
	Accept(a, false);
	Accept(a, false);
	EXPECT_TRUE(InTrade(A));
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 500);

	Accept(b, false);
	Accept(b, false); // the trade is over: no trade to accept
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	EXPECT_FALSE(Deliver(accept, a, a.entity.get()));
	EXPECT_EQ(Together(), before);
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 300);
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 200);
	EXPECT_TRUE(Holds(b, SWORD, 1));
	EXPECT_TRUE(Holds(a, SWORD, 0));
}

// A third player's trade messages change nothing in a trade they are not in
TEST_F(TradeReceivedTests, AThirdPlayerChangesNothingInATradeTheyAreNotIn) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	EXPECT_TRUE(Deliver(Offer(100, { { sword, 1 } }), a, a.entity.get()));
	Accept(a, true);
	Accept(b, true);
	Accept(a, false);
	const auto tradeId = TradeOf(A)->GetTradeId();

	// C asks A, who is trading with B: A is already trading
	GameMessages::ClientTradeRequest request;
	request.i64Invitee = A;
	auto sent = Capture([&] { EXPECT_TRUE(Deliver(request, c, c.entity.get())); });
	const auto replies = SentGameMessages<GameMessages::ServerTradeInitialReply>(sent);
	ASSERT_EQ(replies.size(), 1u);
	EXPECT_EQ(replies[0].resultType, static_cast<int32_t>(eTradeInviteResult::ALREADY_TRADING));
	EXPECT_TRUE(SentGameMessages<GameMessages::ServerTradeInvite>(sent).empty());
	EXPECT_FALSE(InTrade(C));

	// C's messages to A's and B's players, and to their own
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	GameMessages::ClientTradeCancel cancel;
	sent = Capture([&] {
		for (auto* const target : { &a, &b, &c }) {
			EXPECT_FALSE(Deliver(Offer(0, {}), *target, c.entity.get()));
			EXPECT_FALSE(Deliver(accept, *target, c.entity.get()));
			EXPECT_FALSE(Deliver(cancel, *target, c.entity.get()));
		}
	});
	EXPECT_TRUE(sent.empty());
	EXPECT_EQ(TradeOf(A)->GetTradeId(), tradeId);
	EXPECT_EQ(TradeOf(B)->GetTradeId(), tradeId);
	EXPECT_TRUE(TradeOf(A)->GetAccepted());

	// the trade goes on between A and B
	Accept(b, false);
	EXPECT_TRUE(Holds(b, SWORD, 1));
	EXPECT_EQ(b.entity->GetComponent<CharacterComponent>()->GetCoins(), 100);
}

// A request to another player ends the trade the requester was in; that partner is told
TEST_F(TradeReceivedTests, ARequestToSomeoneElseEndsTheOldTrade) {
	Begin(A, B);
	GameMessages::ClientTradeRequest request;
	request.i64Invitee = C;
	auto sent = Capture([&] { EXPECT_TRUE(Deliver(request, a, a.entity.get())); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, B);
	EXPECT_FALSE(InTrade(B));
	EXPECT_EQ(TradeOf(A)->GetPartner(), C);
	EXPECT_EQ(TradeOf(C)->GetPartner(), A);

	// C accepts by asking A: the same trade goes on
	const auto tradeId = TradeOf(A)->GetTradeId();
	request.i64Invitee = A;
	sent = Capture([&] { EXPECT_TRUE(Deliver(request, c, c.entity.get())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::ServerTradeCancel>(sent).empty());
	EXPECT_EQ(TradeOf(A)->GetTradeId(), tradeId);
	EXPECT_EQ(TradeOf(C)->GetTradeId(), tradeId);
}

// A player who disconnects before anyone accepted: the partner is told, nothing changes hands
TEST_F(TradeReceivedTests, APlayerLeavingBeforeAnyAcceptEndsTheTrade) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	auto* const bricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(200, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bricks, 4 } }), b, b.entity.get()));
	const auto before = Together();
	auto sent = Capture([&] { a.entity->GetComponent<TradeComponent>()->Preshutdown(); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, B);
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
	EXPECT_EQ(Together(), before);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, BRICK, 10));

	// B's accepts after that find no trade
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	EXPECT_FALSE(Deliver(accept, b, b.entity.get()));
	EXPECT_EQ(Together(), before);
}

// The player's object going away (a disconnect or a zone change deletes it) ends the trade, with the partner told
TEST_F(TradeReceivedTests, APlayersObjectGoingAwayEndsTheTrade) {
	Begin(A, B);
	b.entity->GetComponent<CharacterComponent>()->SetCoins(300, eLootSourceType::NONE);
	auto* const bricks = Give(b, BRICK, 10);
	auto* const sword = Give(a, SWORD);
	EXPECT_TRUE(Deliver(Offer(100, { { bricks, 4 } }), b, b.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { sword, 1 } }), a, a.entity.get()));
	Accept(b, true);
	Accept(a, true);
	Accept(b, false);
	const auto aCoins = a.entity->GetComponent<CharacterComponent>()->GetCoins();

	auto sent = Capture([&] {
		Game::entityManager->_removeEntity(B);
		b.entity->SetCharacter(nullptr);
		b.entity.reset();
	});
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, A);
	EXPECT_FALSE(InTrade(A));
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), aCoins);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(a, BRICK, 0));

	// A's final accept finds no trade
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	EXPECT_FALSE(Deliver(accept, a, a.entity.get()));
	EXPECT_TRUE(Holds(a, SWORD, 1));
}

// A zone change ends the trade as the world sends the player on (the partner is told) before the player is saved
TEST_F(TradeReceivedTests, AZoneChangeMidTradeEndsItWithNothingMoved) {
	Begin(A, B);
	a.entity->GetComponent<CharacterComponent>()->SetCoins(500, eLootSourceType::NONE);
	auto* const sword = Give(a, SWORD);
	auto* const bricks = Give(b, BRICK, 10);
	EXPECT_TRUE(Deliver(Offer(200, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Deliver(Offer(0, { { bricks, 4 } }), b, b.entity.get()));
	Accept(a, true);
	Accept(b, true);
	const auto before = Together();

	// what the world does for a player it sends to another zone
	auto sent = Capture([&] { TradeOf(A)->CancelTrade(A); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, B);
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(InTrade(B));
	EXPECT_EQ(Together(), before);
	EXPECT_TRUE(Holds(a, SWORD, 1));
	EXPECT_TRUE(Holds(b, BRICK, 10));
	EXPECT_EQ(a.entity->GetComponent<CharacterComponent>()->GetCoins(), 500);
}

// The invited player leaving before they answer frees the one who asked
TEST_F(TradeReceivedTests, TheInviteeLeavingBeforeAnsweringFreesTheRequester) {
	Begin(A, B);
	auto sent = Capture([&] { b.entity->GetComponent<TradeComponent>()->Preshutdown(); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, A);
	EXPECT_FALSE(InTrade(A));

	// A can ask C at once
	GameMessages::ClientTradeRequest request;
	request.i64Invitee = C;
	sent = Capture([&] { EXPECT_TRUE(Deliver(request, a, a.entity.get())); });
	EXPECT_EQ(SentGameMessages<GameMessages::ServerTradeInvite>(sent).size(), 1u);
	EXPECT_EQ(TradeOf(C)->GetPartner(), A);
}

// A partner no longer in the world ends the trade when the player next makes an offer or accepts
TEST_F(TradeReceivedTests, APartnerNoLongerInTheWorldEndsTheTrade) {
	Begin(A, B);
	auto* const sword = Give(a, SWORD);
	Game::entityManager->_removeEntity(B);
	GameMessages::ClientTradeAccept accept;
	accept.bFirst = false;
	auto sent = Capture([&] { EXPECT_FALSE(Deliver(accept, a, a.entity.get())); });
	const auto cancelled = SentGameMessages<GameMessages::ServerTradeCancel>(sent);
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].target, A);
	EXPECT_FALSE(InTrade(A));
	EXPECT_FALSE(Deliver(Offer(0, { { sword, 1 } }), a, a.entity.get()));
	EXPECT_TRUE(Holds(a, SWORD, 1));
	Game::entityManager->_addEntity(b.entity.get());
}

// Only the final accept counts, and only the player's own
TEST_F(TradeReceivedTests, OnlyTheFinalAcceptCounts) {
	Begin(A, B);
	EXPECT_FALSE(TradeOf(A)->GetAccepted());
	Accept(a, true);
	EXPECT_FALSE(TradeOf(A)->GetAccepted());
	Accept(a, false);
	EXPECT_TRUE(TradeOf(A)->GetAccepted());
	EXPECT_FALSE(TradeOf(B)->GetAccepted());
	EXPECT_FALSE(TradeOf(C)->GetAccepted());
}

// A changed offer takes both accepts back, so both have to accept the offers as they are
TEST_F(TradeReceivedTests, AChangedOfferTakesBothAcceptsBack) {
	Begin(A, B);
	auto* const sword = Give(b, SWORD);
	Accept(a, false);
	ASSERT_TRUE(TradeOf(A)->GetAccepted());

	EXPECT_TRUE(Deliver(Offer(0, { { sword, 1 } }), b, b.entity.get()));
	EXPECT_FALSE(TradeOf(A)->GetAccepted());
	EXPECT_FALSE(TradeOf(B)->GetAccepted());

	// the other player's accept alone does not complete the trade
	Accept(b, false);
	EXPECT_TRUE(TradeOf(B)->GetAccepted());
	EXPECT_FALSE(TradeOf(A)->GetAccepted());
	EXPECT_TRUE(InTrade(A));
	EXPECT_TRUE(Holds(b, SWORD, 1));
}
