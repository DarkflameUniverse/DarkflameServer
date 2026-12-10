// Hardcore mode (worldconfig hardcore_*): what a player's death costs and what killing an enemy is worth, read from the
// config by the destroyable component.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "PlayerMessages.h"
#include "SimplePhysicsComponent.h"
#include "User.h"
#include "dConfig.h"
#include "dZoneManager.h"
#include "eLootSourceType.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	class HardcoreDatabase : public TestSQLDatabase {
	public:
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ "<obj v=\"1\"><char cc=\"0\"/></obj>", 1 }; }
		bool SaveCharacterXml(const LWOOBJID, const std::string_view, const uint64_t) override { return true; }
	};
}

class HardcoreTests : public GameDependenciesTest {
protected:
	static constexpr LOT HAT = 1003;
	static constexpr LOT OTHER_HAT = 1004;
	static constexpr LOT ENEMY_LOT = 4321;
	static constexpr LWOOBJID ENEMY = 0x0000400000000200LL;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> enemy;
	InventoryComponent* inventory{};

	void SetUp() override {
		SetUpDependencies();
		Database::_setDatabase(new HardcoreDatabase());
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		for (const auto* const table : { "LootMatrix", "LootTable" }) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + " (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER);");
		}
		RegisterItem(HAT);
		RegisterItem(OTHER_HAT);
		LoadHardcoreConfig();
		Configure({});
		Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFFFFFFFFFELL); // the zone control, whom loot asks

		info.lot = 1;
		user = std::make_unique<User>(ClientAddress(), "player", "key");
		character = std::make_unique<Character>(1, user.get());
		character->UpdateFromDatabase();
		player = std::make_unique<Entity>(character->GetObjectID(), info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		player->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 100.0f, 0.0f, 100.0f });
		player->AddComponent<DestroyableComponent>(-1);
		Game::entityManager->_addEntity(player.get());

		info.lot = ENEMY_LOT;
		enemy = std::make_unique<Entity>(ENEMY, info);
		enemy->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 102.0f, 0.0f, 100.0f });
		auto* const destroyable = enemy->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxHealth(10.0f);
		destroyable->SetHealth(10);
		Game::entityManager->_addEntity(enemy.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(enemy->GetObjectID());
		enemy.reset();
		Game::entityManager->_removeEntity(player->GetObjectID());
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	static void RegisterItem(const LOT lot) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 1;
		component.itemType = 2; // a hat: the items inventory
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	// The worldconfig as these values, read by the server
	// (every other hardcore setting empty, whatever the shipped worldconfig.ini says)
	void Configure(const std::map<std::string, std::string>& values) {
		std::map<std::string, std::string> all;
		for (const auto* const key : { "hardcore_mode", "hardcore_lose_uscore_on_death_percent", "hardcore_uscore_enemies_multiplier", "hardcore_dropinventory_on_death",
			"hardcore_excluded_item_drops", "hardcore_uscore_reduction", "hardcore_uscore_reduced_worlds", "hardcore_uscore_reduced_lots",
			"hardcore_uscore_excluded_enemies", "hardcore_disabled_worlds", "hardcore_coin_keep" }) all[key] = "";
		for (const auto& [key, value] : values) all[key] = value;
		Game::config->SetDatabaseValues(all, {});
		Reload();
	}
	// The server reads the hardcore settings once it has set the zone up, and again whenever the config reloads
	static void LoadHardcoreConfig() { DestroyableComponent::InitializeHardcoreConfig(); }
	static void Reload() { Game::config->ReloadConfig(); } // runs the handlers that read the settings

	static void Revive(Entity& entity) {
		auto* const destroyable = entity.GetComponent<DestroyableComponent>();
		destroyable->SetIsDead(false);
		destroyable->SetHealth(10);
	}

	CharacterComponent& Stats() { return *player->GetComponent<CharacterComponent>(); }
	void Die() { player->GetComponent<DestroyableComponent>()->Smash(LWOOBJID_EMPTY); }
	void Kill() { enemy->GetComponent<DestroyableComponent>()->Smash(player->GetObjectID()); }
};

// Off unless hardcore_mode is 1: a death loses no u-score and the world's own coin loss applies
TEST_F(HardcoreTests, OffByDefaultTheWorldsOwnDeathRulesApply) {
	WorldConfig config;
	config.coinsLostOnDeathPercent = 0.1f;
	config.coinsLostOnDeathMin = 10;
	config.coinsLostOnDeathMax = 500;
	Game::zoneManager->_setWorldConfig(config);
	Game::zoneManager->_setPlayerLoseCoinsOnDeath(true);
	Reload();
	Stats().SetUScore(1000, 0);
	Stats().SetCoins(1000, eLootSourceType::NONE);
	Die();
	EXPECT_EQ(Stats().GetUScore(), 1000);
	EXPECT_EQ(Stats().GetCoins(), 900);

	// "0" and anything else than "1" are off too
	Configure({ { "hardcore_mode", "0" } });
	Kill();
	EXPECT_EQ(Stats().GetUScore(), 1000);
}

// A player's death loses the configured share of their u-score (10 percent unless set) and all their coins unless a share
// is kept; the world's own coin loss does not apply on top
TEST_F(HardcoreTests, DeathLosesUscoreAndCoinsAsConfigured) {
	WorldConfig config;
	config.coinsLostOnDeathPercent = 0.1f;
	config.coinsLostOnDeathMin = 10;
	config.coinsLostOnDeathMax = 500;
	Game::zoneManager->_setWorldConfig(config);
	Game::zoneManager->_setPlayerLoseCoinsOnDeath(true);
	Configure({ { "hardcore_mode", "1" } });
	Stats().SetUScore(1000, 0);
	Stats().SetCoins(1000, eLootSourceType::NONE);
	const auto sent = SentGameMessages<GameMessages::ModifyLEGOScore>(Capture([&] { Die(); }));
	EXPECT_EQ(Stats().GetUScore(), 900); // the default 10 percent
	EXPECT_EQ(Stats().GetCoins(), 0); // none kept unless set
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].score, -100);
	EXPECT_EQ(sent[0].target, player->GetObjectID());
}

TEST_F(HardcoreTests, DeathLossFollowsTheConfigAndItsReload) {
	Configure({ { "hardcore_mode", "1" }, { "hardcore_lose_uscore_on_death_percent", "25" }, { "hardcore_coin_keep", "0.5" } });
	Stats().SetUScore(1000, 0);
	Stats().SetCoins(1001, eLootSourceType::NONE);
	Die();
	EXPECT_EQ(Stats().GetUScore(), 750);
	EXPECT_EQ(Stats().GetCoins(), 500); // rounded down

	// changed while running
	Game::entityManager->_removeEntity(player->GetObjectID());
	Configure({ { "hardcore_mode", "1" }, { "hardcore_lose_uscore_on_death_percent", "not a number" }, { "hardcore_coin_keep", "1" } });
	Game::entityManager->_addEntity(player.get());
	player->GetComponent<DestroyableComponent>()->SetHealth(10);
	Stats().SetUScore(1000, 0);
	Stats().SetCoins(77, eLootSourceType::NONE);
	Revive(*player);
	Die();
	EXPECT_EQ(Stats().GetUScore(), 900); // unreadable: the default
	EXPECT_EQ(Stats().GetCoins(), 77);
}

// A world in hardcore_disabled_worlds plays by the world's rules whatever hardcore_mode says
TEST_F(HardcoreTests, ADisabledWorldIsNotHardcore) {
	Configure({ { "hardcore_mode", "1" }, { "hardcore_disabled_worlds", "5,1,7" } });
	Stats().SetUScore(1000, 0);
	Die();
	EXPECT_EQ(Stats().GetUScore(), 1000);

	Configure({ { "hardcore_mode", "1" }, { "hardcore_disabled_worlds", "5,7" } });
	Game::entityManager->_removeEntity(player->GetObjectID());
	Game::entityManager->_addEntity(player.get());
	Revive(*player);
	Die();
	EXPECT_EQ(Stats().GetUScore(), 900);
}

// A death drops the items of the player's inventory, all but those excluded
TEST_F(HardcoreTests, DeathDropsTheInventoryExceptExcludedItems) {
	new Item(0x7201, HAT, inventory->GetInventory(eInventoryType::ITEMS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	new Item(0x7202, OTHER_HAT, inventory->GetInventory(eInventoryType::ITEMS), 1, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);

	Configure({ { "hardcore_mode", "1" } });
	Die(); // the inventory stays unless asked for
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetLotCount(HAT), 1u);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetLotCount(OTHER_HAT), 1u);

	Configure({ { "hardcore_mode", "1" }, { "hardcore_dropinventory_on_death", "1" }, { "hardcore_excluded_item_drops", "1004" } });
	Revive(*player);
	Die();
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetLotCount(HAT), 0u);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetLotCount(OTHER_HAT), 1u);
}

// Killing an enemy gives the player u-score by its health: 2 times its health unless set, nothing for an excluded enemy,
// a reduced share for the enemies and the world named
TEST_F(HardcoreTests, KillingAnEnemyIsWorthItsHealthTimesTheMultiplier) {
	Configure({ { "hardcore_mode", "1" } });
	const auto sent = SentGameMessages<GameMessages::ModifyLEGOScore>(Capture([&] { Kill(); }));
	EXPECT_EQ(Stats().GetUScore(), 20);
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].score, 20);
	EXPECT_EQ(sent[0].target, player->GetObjectID());
}

TEST_F(HardcoreTests, KillRewardFollowsTheConfig) {
	auto Reward = [&](const std::map<std::string, std::string>& values) {
		Game::entityManager->_removeEntity(ENEMY);
		Revive(*enemy);
		enemy->GetComponent<DestroyableComponent>()->SetHealth(10);
		Game::entityManager->_addEntity(enemy.get());
		Stats().SetUScore(0, 0);
		Configure(values);
		Kill();
		return Stats().GetUScore();
	};
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_enemies_multiplier", "3" } }), 30);
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_excluded_enemies", "1,4321" } }), 0);
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_reduced_lots", "4321" }, { "hardcore_uscore_reduction", "0.5" } }), 10);
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_reduced_lots", "4322" }, { "hardcore_uscore_reduction", "0.5" } }), 20);
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_reduced_worlds", "1" }, { "hardcore_uscore_reduction", "0.5" } }), 10);
	EXPECT_EQ(Reward({ { "hardcore_mode", "1" }, { "hardcore_uscore_reduced_worlds", "2" }, { "hardcore_uscore_reduction", "0.5" } }), 20);
	// off: nothing
	EXPECT_EQ(Reward({ { "hardcore_mode", "0" } }), 0);
}
