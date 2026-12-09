#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "AchievementVendorComponent.h"
#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PropertyVendorComponent.h"
#include "SimplePhysicsComponent.h"
#include "VendorComponent.h"
#include "VendorMessages.h"
#include "eVendorTransactionResult.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The vendor messages a client sends: only a player at the vendor is heard
class VendorReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID NEAR_PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID FAR_PLAYER = 0x1000000000000002LL;
	static constexpr LWOOBJID VENDOR = 0x0000400000000100LL;

	std::unique_ptr<Entity> nearPlayer;
	std::unique_ptr<Entity> farPlayer;
	std::unique_ptr<Entity> vendor;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		// the vendors' stock tables, with no rows
		for (const auto* const table : { "LootMatrix", "LootTable", "VendorComponent" }) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + " (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER);");
		}
		info.lot = 1;
		nearPlayer = MakeAt(NEAR_PLAYER, { 100.0f, 0.0f, 100.0f });
		farPlayer = MakeAt(FAR_PLAYER, { 500.0f, 0.0f, 500.0f });
		info.lot = 6000;
		vendor = MakeAt(VENDOR, { 105.0f, 0.0f, 100.0f });
	}

	void TearDown() override {
		for (const auto id : { NEAR_PLAYER, FAR_PLAYER, VENDOR }) Game::entityManager->_removeEntity(id);
		vendor.reset();
		nearPlayer.reset();
		farPlayer.reset();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> MakeAt(const LWOOBJID id, const NiPoint3& position) {
		auto entity = std::make_unique<Entity>(id, info);
		entity->AddComponent<SimplePhysicsComponent>(-1)->SetPosition(position);
		Game::entityManager->_addEntity(entity.get());
		return entity;
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	template<typename Msg>
	bool DeliverInternal(Msg msg, Entity& target) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		return target.HandleMsg(event);
	}
};

TEST_F(VendorReceivedTests, TheStockIsSentToAPlayerAtTheVendor) {
	vendor->AddComponent<VendorComponent>(-1);
	GameMessages::RequestVendorStatusUpdate request;

	auto sent = Capture([&] {
		EXPECT_FALSE(Deliver(request, *vendor, nullptr));
		EXPECT_FALSE(Deliver(request, *vendor, farPlayer.get()));
		EXPECT_FALSE(DeliverInternal(request, *vendor));
	});
	EXPECT_TRUE(sent.empty());

	sent = Capture([&] { EXPECT_TRUE(Deliver(request, *vendor, nearPlayer.get())); });
	const auto status = SentGameMessages<GameMessages::VendorStatusUpdate>(sent);
	ASSERT_EQ(status.size(), 1u);
	EXPECT_TRUE(status[0].bUpdateOnly);
}

TEST_F(VendorReceivedTests, OnlyAPlayerAtTheVendorBuysSellsAndBuysBack) {
	vendor->AddComponent<VendorComponent>(-1);
	GameMessages::BuyFromVendor buy;
	buy.count = 0; // the vendor answers it with a failed purchase, whoever sends it from where it may
	buy.item = 1727;
	GameMessages::SellToVendor sell;
	GameMessages::BuybackFromVendor buyback;

	auto sent = Capture([&] {
		for (auto* const sender : { static_cast<Entity*>(nullptr), farPlayer.get() }) {
			EXPECT_FALSE(Deliver(buy, *vendor, sender));
			EXPECT_FALSE(Deliver(sell, *vendor, sender));
			EXPECT_FALSE(Deliver(buyback, *vendor, sender));
		}
	});
	EXPECT_TRUE(sent.empty());
	// the server's own send names no player
	EXPECT_FALSE(DeliverInternal(buy, *vendor));
	EXPECT_FALSE(DeliverInternal(sell, *vendor));

	sent = Capture([&] { EXPECT_TRUE(Deliver(buy, *vendor, nearPlayer.get())); });
	const auto results = SentGameMessages<GameMessages::VendorTransactionResult>(sent);
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].iResult, eVendorTransactionResult::PURCHASE_FAIL);
	EXPECT_TRUE(Deliver(sell, *vendor, nearPlayer.get()));
	EXPECT_TRUE(Deliver(buyback, *vendor, nearPlayer.get()));
}

// The distance is the object's interaction distance and the slack
TEST_F(VendorReceivedTests, TheReachIsTheInteractionDistanceAndTheSlack) {
	vendor->AddComponent<VendorComponent>(-1);
	GameMessages::RequestVendorStatusUpdate request;
	const auto reach = vendor->GetInteractionDistance() + BaseVendorComponent::AT_OBJECT_SLACK;

	nearPlayer->SetPosition({ 105.0f + reach - 0.5f, 0.0f, 100.0f });
	EXPECT_TRUE(Deliver(request, *vendor, nearPlayer.get()));
	nearPlayer->SetPosition({ 105.0f + reach + 0.5f, 0.0f, 100.0f });
	EXPECT_FALSE(Deliver(request, *vendor, nearPlayer.get()));
}

// An achievement vendor and a property vendor are bought from only by a player at them, and only when no vendor (16)
// stands before them on the object
TEST_F(VendorReceivedTests, AchievementAndPropertyVendorsAreBoughtFromAtTheVendorToo) {
	vendor->AddComponent<AchievementVendorComponent>(-1);
	GameMessages::BuyFromVendor buy;
	buy.count = 0;
	buy.item = 1727;
	EXPECT_FALSE(Deliver(buy, *vendor, nullptr));
	EXPECT_FALSE(Deliver(buy, *vendor, farPlayer.get()));
	auto sent = Capture([&] { EXPECT_TRUE(Deliver(buy, *vendor, nearPlayer.get())); });
	EXPECT_EQ(SentGameMessages<GameMessages::VendorTransactionResult>(sent).size(), 1u);

	// the object's vendor comes first: it is the only one that buys
	vendor->AddComponent<VendorComponent>(-1);
	sent = Capture([&] { EXPECT_TRUE(Deliver(buy, *vendor, nearPlayer.get())); });
	EXPECT_EQ(SentGameMessages<GameMessages::VendorTransactionResult>(sent).size(), 1u);
}

// Only the object's vendor (16) answers the stock request and a sale, not an achievement vendor
TEST_F(VendorReceivedTests, AnAchievementVendorDoesNotAnswerTheStockRequest) {
	vendor->AddComponent<AchievementVendorComponent>(-1);
	GameMessages::RequestVendorStatusUpdate request;
	GameMessages::SellToVendor sell;
	EXPECT_FALSE(Deliver(request, *vendor, nearPlayer.get()));
	EXPECT_FALSE(Deliver(sell, *vendor, nearPlayer.get()));
}

// A property vendor is rented from only by a player at it
TEST_F(VendorReceivedTests, APropertyVendorIsNotBoughtFromAwayFromIt) {
	vendor->AddComponent<PropertyVendorComponent>(-1);
	GameMessages::BuyFromVendor buy;
	buy.item = 1727;
	auto sent = Capture([&] {
		EXPECT_FALSE(Deliver(buy, *vendor, nullptr));
		EXPECT_FALSE(Deliver(buy, *vendor, farPlayer.get()));
		EXPECT_FALSE(DeliverInternal(buy, *vendor));
	});
	EXPECT_TRUE(sent.empty());
}
