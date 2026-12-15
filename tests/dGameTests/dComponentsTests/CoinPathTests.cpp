// Every way a player's coins change: vendors (buy, sell, buy back), coin pickups (also each team member's own share),
// mission rewards, coins lost on death, the mail fee, the GM coin commands and property rent. Each test checks the
// coins on both sides and that none are made or lost on the way (trades are in TradeComponentTests).
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDMissionsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DEVGMCommands.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "InventoryMessages.h"
#include "Mail.h"
#include "MissionMessages.h"
#include "MissionComponent.h"
#include "PlayerMessages.h"
#include "PropertyRent.h"
#include <ctime>
#include "SimplePhysicsComponent.h"
#include "User.h"
#include "VendorComponent.h"
#include "VendorMessages.h"
#include "dConfig.h"
#include "dZoneManager.h"
#include "tinyxml2.h"
#include "eLootSourceType.h"
#include "eReplicaComponentType.h"
#include "eVendorTransactionResult.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	class CoinDatabase : public TestSQLDatabase {
	public:
		std::vector<MailInfo> mail;
		std::vector<RentRate> rates;
		std::vector<OwnedProperty> properties;
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ "<obj v=\"1\"><char cc=\"0\"/></obj>", 1 }; }
		bool SaveCharacterXml(const LWOOBJID, const std::string_view, const uint64_t) override { return true; }
		std::optional<ICharInfo::Info> GetCharacterInfo(const std::string_view name) override {
			if (name != "Receiver") return std::nullopt;
			ICharInfo::Info info;
			info.name = "Receiver";
			info.id = 77;
			return info;
		}
		void InsertNewMail(const MailInfo& sent) override { mail.push_back(sent); }
		std::vector<RentRate> GetPropertyRentRates() override { return rates; }
		std::vector<OwnedProperty> GetPropertiesOfOwner(LWOOBJID) override { return properties; }
		void SetPropertyRent(LWOOBJID propertyId, int64_t, int64_t due) override {
			for (auto& property : properties) if (property.id == propertyId) { property.rentDue = due; property.rentExpiredAt = 0; }
		}
		void SetPropertyRentExpired(LWOOBJID propertyId, int64_t expiredAt) override {
			for (auto& property : properties) if (property.id == propertyId) property.rentExpiredAt = expiredAt;
		}
	};
}

class CoinPathTests : public GameDependenciesTest {
protected:
	static constexpr LOT HAT = 1003;
	static constexpr LWOOBJID VENDOR = 0x0000400000000100LL;
	static constexpr uint32_t REWARD_MISSION = 994001;

	struct Player {
		std::unique_ptr<User> user;
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
		InventoryComponent* inventory{};
	};
	Player a, b, c, d;
	std::unique_ptr<Entity> vendor;
	CoinDatabase* database{};

	void SetUp() override {
		SetUpDependencies();
		database = new CoinDatabase();
		Database::_setDatabase(database);
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ZoneTable (zoneID INTEGER, DisplayDescription TEXT);");
		for (const auto* const table : { "LootMatrix", "LootTable", "VendorComponent" }) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + " (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER);");
		}
		RegisterItem(HAT, 100);
		Make(a, 1, { 100.0f, 0.0f, 100.0f });
		Make(b, 2, { 101.0f, 0.0f, 100.0f });
	}

	void TearDown() override {
		if (vendor) Game::entityManager->_removeEntity(vendor->GetObjectID());
		vendor.reset();
		for (auto* const p : { &a, &b, &c, &d }) {
			if (p->entity) {
				Game::entityManager->_removeEntity(p->entity->GetObjectID());
				p->entity->SetCharacter(nullptr);
				p->entity.reset();
			}
			p->character.reset();
			p->user.reset();
		}
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		TearDownDependencies();
	}

	static void RegisterItem(const LOT lot, const int32_t baseValue) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 1;
		component.baseValue = baseValue;
		component.itemType = 2; // a hat: the items inventory
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	void Make(Player& p, const LWOOBJID characterId, const NiPoint3& position) {
		info.lot = 1;
		p.user = std::make_unique<User>(ClientAddress(), "player", "key");
		p.character = std::make_unique<Character>(characterId, p.user.get());
		p.character->UpdateFromDatabase();
		p.entity = std::make_unique<Entity>(p.character->GetObjectID(), info);
		p.inventory = p.entity->AddComponent<InventoryComponent>(-1);
		p.entity->SetCharacter(p.character.get());
		p.character->SetEntity(p.entity.get());
		p.entity->AddComponent<MissionComponent>(-1);
		p.entity->AddComponent<CharacterComponent>(-1, p.character.get(), ClientAddress())->InitializeStatisticsFromString("");
		p.entity->AddComponent<SimplePhysicsComponent>(-1)->SetPosition(position);
		p.entity->AddComponent<DestroyableComponent>(-1);
		Game::entityManager->_addEntity(p.entity.get());
	}

	// The two places a coin change goes through
	static int64_t Coins(const Player& p) { return p.entity->GetComponent<CharacterComponent>()->GetCoins(); }
	static void SetCoins(Player& p, const int64_t coins) { p.entity->GetComponent<CharacterComponent>()->SetCoins(coins, eLootSourceType::NONE); }

	// The player's coins and the most they can hold, as a save loads them
	static void Wallet(Player& p, const int64_t coins, const int64_t most) {
		tinyxml2::XMLDocument doc;
		doc.Parse(("<obj v=\"1\"><mf/><char cc=\"" + std::to_string(coins) + "\" cm=\"" + std::to_string(most) + "\"/></obj>").c_str());
		p.entity->GetComponent<CharacterComponent>()->LoadFromSaveData(doc);
	}

	// The SetCurrency messages sent while running f, by their new totals
	static std::vector<int64_t> SetCurrencyTotals(const std::function<void()>& f) {
		std::vector<int64_t> totals;
		for (const auto& msg : SentGameMessages<GameMessages::SetCurrency>(Capture(f))) totals.push_back(msg.currency);
		return totals;
	}

	VendorComponent* MakeVendor() {
		info.lot = 6000;
		vendor = std::make_unique<Entity>(VENDOR, info);
		vendor->SetVar<std::u16string>(u"vendorInvOverride", u"1003");
		vendor->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 102.0f, 0.0f, 100.0f });
		auto* const vendorComponent = vendor->AddComponent<VendorComponent>(-1);
		Game::entityManager->_addEntity(vendor.get());
		vendorComponent->RefreshInventory();
		vendorComponent->SetBuyScalar(1.0f);
		vendorComponent->SetSellScalar(0.25f);
		return vendorComponent;
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity& sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = &sender;
		return target.HandleMsg(event);
	}

	Item* Held(const Player& p, const eInventoryType type) {
		for (const auto& [id, item] : p.inventory->GetInventory(type)->GetItems()) if (item->GetLot() == HAT) return item;
		return nullptr;
	}
};

// Buying takes the price and gives the item; a player short on coins keeps them and gets nothing
TEST_F(CoinPathTests, VendorBuy) {
	MakeVendor();
	SetCoins(a, 150);
	GameMessages::BuyFromVendor buy;
	buy.item = HAT;
	buy.count = 1;
	EXPECT_EQ(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(buy, *vendor, *a.entity)); }), std::vector<int64_t>{ 50 });
	EXPECT_EQ(Coins(a), 50);
	EXPECT_EQ(a.inventory->GetLotCount(HAT), 1u);

	EXPECT_TRUE(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(buy, *vendor, *a.entity)); }).empty());
	EXPECT_EQ(Coins(a), 50);
	EXPECT_EQ(a.inventory->GetLotCount(HAT), 1u);
}

// Selling pays the sell price; buying it back costs the same and returns the item
TEST_F(CoinPathTests, VendorSellAndBuyback) {
	MakeVendor();
	SetCoins(a, 10);
	a.inventory->AddItem(HAT, 1, eLootSourceType::NONE);
	auto* const hat = Held(a, eInventoryType::ITEMS);
	ASSERT_NE(hat, nullptr);
	GameMessages::SellToVendor sell;
	sell.itemObjID = hat->GetId();
	sell.count = 1;
	EXPECT_EQ(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(sell, *vendor, *a.entity)); }), std::vector<int64_t>{ 35 });
	EXPECT_EQ(Coins(a), 35);
	auto* const soldHat = Held(a, eInventoryType::VENDOR_BUYBACK);
	ASSERT_NE(soldHat, nullptr);
	EXPECT_EQ(Held(a, eInventoryType::ITEMS), nullptr);

	// Short on coins: nothing moves
	SetCoins(a, 20);
	GameMessages::BuybackFromVendor buyback;
	buyback.item = soldHat->GetId();
	buyback.count = 1;
	EXPECT_TRUE(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(buyback, *vendor, *a.entity)); }).empty());
	EXPECT_EQ(Coins(a), 20);
	EXPECT_EQ(Held(a, eInventoryType::ITEMS), nullptr);

	SetCoins(a, 35);
	EXPECT_EQ(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(buyback, *vendor, *a.entity)); }), std::vector<int64_t>{ 10 });
	EXPECT_EQ(Coins(a), 10);
	EXPECT_NE(Held(a, eInventoryType::ITEMS), nullptr);
	EXPECT_EQ(Held(a, eInventoryType::VENDOR_BUYBACK), nullptr);
}

// Each team member gets their own share of dropped coins and picks up only that, once
TEST_F(CoinPathTests, CoinPickupPerMember) {
	SetCoins(a, 5);
	for (auto* const p : { &a, &b }) {
		GameMessages::DropClientLoot drop;
		drop.target = p->entity->GetObjectID();
		drop.ownerID = p->entity->GetObjectID();
		drop.currency = 30;
		drop.item = LOT_NULL;
		GameMessages::DeliverLocally(drop);
	}
	GameMessages::PickupCurrency pickup;
	pickup.currency = 30;
	pickup.position = NiPoint3(1.0f, 2.0f, 3.0f);
	EXPECT_EQ(SetCurrencyTotals([&] { Deliver(pickup, *a.entity, *a.entity); }), std::vector<int64_t>{ 35 });
	// The same coins again, or more than were dropped: nothing
	EXPECT_TRUE(SetCurrencyTotals([&] { Deliver(pickup, *a.entity, *a.entity); }).empty());
	EXPECT_EQ(Coins(a), 35);
	// Another player can not pick up a member's share
	EXPECT_FALSE(Deliver(pickup, *a.entity, *b.entity));
	EXPECT_EQ(Coins(a), 35);
	pickup.currency = 31;
	EXPECT_TRUE(SetCurrencyTotals([&] { Deliver(pickup, *b.entity, *b.entity); }).empty());
	pickup.currency = 30;
	EXPECT_EQ(SetCurrencyTotals([&] { Deliver(pickup, *b.entity, *b.entity); }), std::vector<int64_t>{ 30 });
	EXPECT_EQ(Coins(b), 30);
}

// A mission's coin reward is added once when it completes, and the repeat reward on each repeat
TEST_F(CoinPathTests, MissionReward) {
	CDMissions row{};
	row.id = REWARD_MISSION;
	row.isMission = true;
	row.repeatable = true;
	row.cooldownTime = -1;
	row.reward_currency = 300;
	row.reward_currency_repeatable = 40;
	row.reward_item1_count = row.reward_item2_count = row.reward_item3_count = row.reward_item4_count = -1;
	row.reward_item1_repeat_count = row.reward_item2_repeat_count = row.reward_item3_repeat_count = row.reward_item4_repeat_count = -1;
	CDClientManager::GetEntriesMutable<CDMissionsTable>().push_back(row);
	SetCoins(a, 7);
	auto* const missions = a.entity->GetComponent<MissionComponent>();
	missions->AcceptMission(REWARD_MISSION, true);
	EXPECT_EQ(SetCurrencyTotals([&] { missions->CompleteMission(REWARD_MISSION, true); }), std::vector<int64_t>{ 307 });
	EXPECT_EQ(Coins(a), 307);
	missions->AcceptMission(REWARD_MISSION, true);
	missions->CompleteMission(REWARD_MISSION, true);
	EXPECT_EQ(Coins(a), 347);
}

// Dying where players lose coins drops a share of them (clamped to the world's minimum and maximum); the player can
// pick up just that back
TEST_F(CoinPathTests, DeathCoinLoss) {
	WorldConfig config;
	config.coinsLostOnDeathPercent = 0.1f;
	config.coinsLostOnDeathMin = 10;
	config.coinsLostOnDeathMax = 500;
	Game::zoneManager->_setWorldConfig(config);
	Game::zoneManager->_setPlayerLoseCoinsOnDeath(true);

	SetCoins(a, 1000);
	a.entity->GetComponent<DestroyableComponent>()->Smash(LWOOBJID_EMPTY);
	EXPECT_EQ(Coins(a), 900);
	GameMessages::PickupCurrency pickup;
	pickup.currency = 100;
	Deliver(pickup, *a.entity, *a.entity);
	Deliver(pickup, *a.entity, *a.entity);
	EXPECT_EQ(Coins(a), 1000);

	// Fewer than the minimum: nothing is lost
	SetCoins(b, 9);
	b.entity->GetComponent<DestroyableComponent>()->Smash(LWOOBJID_EMPTY);
	EXPECT_EQ(Coins(b), 9);
	// The maximum
	Make(c, 3, { 100.0f, 0.0f, 100.0f });
	SetCoins(c, 100000);
	c.entity->GetComponent<DestroyableComponent>()->Smash(LWOOBJID_EMPTY);
	EXPECT_EQ(Coins(c), 99500);

	// A world where players keep their coins
	Game::zoneManager->_setPlayerLoseCoinsOnDeath(false);
	Make(d, 4, { 100.0f, 0.0f, 100.0f });
	SetCoins(d, 1000);
	d.entity->GetComponent<DestroyableComponent>()->Smash(LWOOBJID_EMPTY);
	EXPECT_TRUE(d.entity->GetComponent<DestroyableComponent>()->GetIsDead());
	EXPECT_EQ(Coins(d), 1000);
}

// Sending mail costs the world's fee; a player without it sends nothing and keeps their coins
TEST_F(CoinPathTests, MailFee) {
	WorldConfig config;
	config.mailBaseFee = 25;
	Game::zoneManager->_setWorldConfig(config);
	Mail::SendRequest request;
	request.player = a.entity.get();
	request.sysAddr = ClientAddress();
	request.mailInfo.recipient = "Receiver";
	request.mailInfo.subject = "hi";

	SetCoins(a, 20);
	request.Handle();
	EXPECT_EQ(Coins(a), 20);
	EXPECT_TRUE(database->mail.empty());

	SetCoins(a, 30);
	request.Handle();
	EXPECT_EQ(Coins(a), 5);
	EXPECT_EQ(database->mail.size(), 1u);
}

// The GM commands: add coins, or set them
TEST_F(CoinPathTests, SlashCommands) {
	SetCoins(a, 100);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "250");
	EXPECT_EQ(Coins(a), 350);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "-50");
	EXPECT_EQ(Coins(a), 300);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "lots");
	EXPECT_EQ(Coins(a), 300);
	DEVGMCommands::SetCurrency(a.entity.get(), ClientAddress(), "42");
	EXPECT_EQ(Coins(a), 42);
	DEVGMCommands::SetCurrency(a.entity.get(), ClientAddress(), "-1");
	EXPECT_EQ(Coins(a), 0);
}

// Nothing is taken at login: rent is only paid with the plaque's Renew. A property rented while rent was off gets its
// first due date a week out; an expired lease is handled once, with the expired mail
TEST_F(CoinPathTests, PropertyRent) {
	Game::config->SetDatabaseValues({ { "property_rent_enabled", "1" } }, {});
	database->rates.push_back({ .mapId = 1150, .price = 400, .periodDays = 7 });
	database->properties.push_back({ .id = 0x5000, .zoneId = 1150, .rentDue = 0, .name = "home" });

	SetCoins(a, 1000);
	const auto before = static_cast<int64_t>(std::time(nullptr));
	PropertyRent::OnOwnerLoaded(a.entity.get());
	a.entity->Update(0.0f); // the timer is added
	a.entity->Update(6.0f);
	EXPECT_EQ(Coins(a), 1000);
	EXPECT_GE(database->properties[0].rentDue, before + 7 * PropertyRentRules::DAY);
	EXPECT_TRUE(database->mail.empty());

	// Expired: the mail, once, and still nothing taken
	database->properties[0].rentDue = 1;
	PropertyRent::OnOwnerLoaded(a.entity.get());
	a.entity->Update(0.0f); // the timer is added
	a.entity->Update(6.0f);
	EXPECT_EQ(Coins(a), 1000);
	EXPECT_EQ(database->properties[0].rentExpiredAt, 1);
	ASSERT_EQ(database->mail.size(), 1u);
	EXPECT_EQ(database->mail[0].subject, "%[UGG_PM_MAIL_PROPERTY_EXPIRED_SUBJECT]");
	EXPECT_EQ(database->mail[0].senderUsername, "%[MAIL_INTERNAL_PROPERTY_MANAGER]");
	PropertyRent::CheckOwner(*a.entity);
	EXPECT_EQ(database->mail.size(), 1u);
}

// The most coins a player can hold (cm): a gain past it keeps what fits, the rest is lost, as live; the client is
// still told the coins asked for. Pickups, vendor sells and mission rewards are not refused.
TEST_F(CoinPathTests, PickupPastTheMost) {
	Wallet(a, 90, 100);
	GameMessages::DropClientLoot drop;
	drop.target = drop.ownerID = a.entity->GetObjectID();
	drop.currency = 30;
	drop.item = LOT_NULL;
	GameMessages::DeliverLocally(drop);
	GameMessages::PickupCurrency pickup;
	pickup.currency = 30;
	EXPECT_EQ(SetCurrencyTotals([&] { Deliver(pickup, *a.entity, *a.entity); }), std::vector<int64_t>{ 120 });
	EXPECT_EQ(Coins(a), 100);
	// The dropped coins were picked up: not again
	EXPECT_TRUE(SetCurrencyTotals([&] { Deliver(pickup, *a.entity, *a.entity); }).empty());
	EXPECT_EQ(Coins(a), 100);
}

TEST_F(CoinPathTests, VendorSellPastTheMost) {
	MakeVendor();
	Wallet(a, 100, 100);
	a.inventory->AddItem(HAT, 1, eLootSourceType::NONE);
	auto* const hat = Held(a, eInventoryType::ITEMS);
	ASSERT_NE(hat, nullptr);
	GameMessages::SellToVendor sell;
	sell.itemObjID = hat->GetId();
	sell.count = 1;
	EXPECT_EQ(SetCurrencyTotals([&] { EXPECT_TRUE(Deliver(sell, *vendor, *a.entity)); }), std::vector<int64_t>{ 125 });
	EXPECT_EQ(Coins(a), 100);
	EXPECT_NE(Held(a, eInventoryType::VENDOR_BUYBACK), nullptr);
}

TEST_F(CoinPathTests, MissionRewardPastTheMost) {
	CDMissions row{};
	row.id = REWARD_MISSION;
	row.isMission = true;
	row.cooldownTime = -1;
	row.reward_currency = 300;
	row.reward_item1_count = row.reward_item2_count = row.reward_item3_count = row.reward_item4_count = -1;
	row.reward_item1_repeat_count = row.reward_item2_repeat_count = row.reward_item3_repeat_count = row.reward_item4_repeat_count = -1;
	CDClientManager::GetEntriesMutable<CDMissionsTable>().push_back(row);
	Wallet(a, 290, 300);
	auto* const missions = a.entity->GetComponent<MissionComponent>();
	missions->AcceptMission(REWARD_MISSION, true);
	EXPECT_EQ(SetCurrencyTotals([&] { missions->CompleteMission(REWARD_MISSION, true); }), std::vector<int64_t>{ 590 });
	EXPECT_EQ(Coins(a), 300);
}

// The GM coin command past the largest int64 stops there instead of wrapping around to nothing
TEST_F(CoinPathTests, SlashCommandPastTheMost) {
	SetCoins(a, 100);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "9223372036854775807");
	EXPECT_EQ(Coins(a), INT64_MAX);
	EXPECT_EQ(SetCurrencyTotals([&] { DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "5"); }), std::vector<int64_t>{ INT64_MAX });
	EXPECT_EQ(Coins(a), INT64_MAX);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "-9223372036854775808");
	EXPECT_EQ(Coins(a), 0);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "-9223372036854775808");
	EXPECT_EQ(Coins(a), 0);

	Wallet(a, 10, 50);
	DEVGMCommands::FreeMoney(a.entity.get(), ClientAddress(), "100");
	EXPECT_EQ(Coins(a), 50);
	DEVGMCommands::SetCurrency(a.entity.get(), ClientAddress(), "70");
	EXPECT_EQ(Coins(a), 50);
}
