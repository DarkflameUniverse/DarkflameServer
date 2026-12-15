#include "GameDependencies.h"

#include "ActivityMessages.h"
#include "CDActivityRewardsTable.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDCurrencyTableTable.h"
#include "CDItemComponentTable.h"
#include "CDLootMatrixTable.h"
#include "CDLootTableTable.h"
#include "CDObjectsTable.h"
#include "CDRarityTableTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Loot.h"
#include "ScriptedActivityComponent.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>

// GetActivityReward shows the reward DistributeActivityRewards gives: the activity rolls the user's reward once, for
// the user's rating, and both use that roll.
class ActivityRewardTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID ACTIVITY = 0x1000000000000030LL;
	static constexpr LOT HAT = 97100;
	static constexpr LOT SHIRT = 97101;
	static constexpr LOT PANTS = 97102;
	static constexpr uint32_t MATRIX = 97110;
	static constexpr uint32_t TABLE = 97111;
	static constexpr uint32_t TABLE_2 = 97112;
	static constexpr uint32_t RARITY = 97113;
	static constexpr uint32_t CURRENCY = 97114;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> activity;
	std::unique_ptr<Character> character;
	InventoryComponent* inventory{};
	CharacterComponent* characterComponent{};
	ScriptedActivityComponent* activityComponent{};
	uint32_t activityID{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS RenderComponent (id INTEGER, icon_asset TEXT);");
		CDClientDatabase::ExecuteDML("DELETE FROM RenderComponent;");
		CDClientDatabase::ExecuteDML("INSERT INTO RenderComponent VALUES (97200, '..\\textures\\ui\\inventory\\hats\\hat.dds');");
		RegisterItem(HAT, "hat_item", 97200);
		RegisterItem(SHIRT, "shirt_item", -1);
		RegisterItem(PANTS, "pants_item", -1);

		info.lot = 1;
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		inventory->GetInventory(eInventoryType::ITEMS)->SetSize(20);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		// No client address: the test database has no persistent IDs, so the items get generated ones
		characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), UNASSIGNED_SYSTEM_ADDRESS);
		characterComponent->InitializeStatisticsFromString("");
		info.lot = 0;
		activity = std::make_unique<Entity>(ACTIVITY, info);
		activityComponent = activity->AddComponent<ScriptedActivityComponent>(-1);
		activityID = static_cast<uint32_t>(activityComponent->GetActivityID());
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(activity.get());

		// The reward for rating 0: a hat and one of a shirt or pants, and 10 to 1000 coins
		CDClientManager::GetEntriesMutable<CDActivityRewardsTable>().push_back(CDActivityRewards{
			.objectTemplate = activityID, .ActivityRewardIndex = 1, .activityRating = 0, .LootMatrixIndex = MATRIX,
			.CurrencyIndex = CURRENCY, .ChallengeRating = 1, .description = "" });
		CDClientManager::GetEntriesMutable<CDCurrencyTableTable>().push_back(CDCurrencyTable{
			.currencyIndex = CURRENCY, .npcminlevel = 1, .minvalue = 10, .maxvalue = 1000, .id = 0 });
		CDClientManager::GetEntriesMutable<CDLootMatrixTable>()[MATRIX] = {
			CDLootMatrix{ .LootTableIndex = TABLE, .RarityTableIndex = RARITY, .percent = 1.0f, .minToDrop = 1, .maxToDrop = 1, .flagID = 0 },
			CDLootMatrix{ .LootTableIndex = TABLE_2, .RarityTableIndex = RARITY, .percent = 1.0f, .minToDrop = 1, .maxToDrop = 1, .flagID = 0 },
		};
		CDClientManager::GetEntriesMutable<CDLootTableTable>()[TABLE] = { CDLootTable{ HAT, TABLE, false, 0 } };
		CDClientManager::GetEntriesMutable<CDLootTableTable>()[TABLE_2] = { CDLootTable{ SHIRT, TABLE_2, false, 0 }, CDLootTable{ PANTS, TABLE_2, false, 0 } };
		CDClientManager::GetEntriesMutable<CDRarityTableTable>()[RARITY] = { CDRarityTable{ 1.0f, 1 } };
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(ACTIVITY);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		activity.reset();
		character.reset();
		std::erase_if(CDClientManager::GetEntriesMutable<CDActivityRewardsTable>(), [this](const CDActivityRewards& row) { return row.objectTemplate == activityID; });
		std::erase_if(CDClientManager::GetEntriesMutable<CDCurrencyTableTable>(), [](const CDCurrencyTable& row) { return row.currencyIndex == CURRENCY; });
		CDClientManager::GetEntriesMutable<CDLootMatrixTable>().erase(MATRIX);
		CDClientManager::GetEntriesMutable<CDLootTableTable>().erase(TABLE);
		CDClientManager::GetEntriesMutable<CDLootTableTable>().erase(TABLE_2);
		CDClientManager::GetEntriesMutable<CDRarityTableTable>().erase(RARITY);
		TearDownDependencies();
	}

	static void RegisterItem(const LOT lot, const std::string& name, const int32_t renderComponent) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		if (renderComponent != -1) {
			registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::RENDER) << 32 | static_cast<uint64_t>(lot), static_cast<uint32_t>(renderComponent));
		}
		CDItemComponent component{};
		component.id = componentID;
		component.rarity = 1;
		component.stackSize = 999;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
		CDObjects object{};
		object.id = lot;
		object.name = name;
		CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(lot, object);
	}

	GameMessages::GetActivityReward Shown() {
		GameMessages::GetActivityReward msg;
		msg.target = ACTIVITY;
		msg.playerID = PLAYER;
		EXPECT_TRUE(activity->HandleMsg(msg));
		return msg;
	}

	void Distribute() {
		GameMessages::DistributeActivityRewards msg;
		msg.target = ACTIVITY;
		msg.userID = PLAYER;
		msg.bAutoAddItems = true;
		msg.bAutoAddCurrency = true;
		EXPECT_TRUE(activity->HandleMsg(msg));
	}

	// The second item shown: the shirt or the pants
	LOT SecondItem(const GameMessages::GetActivityReward& shown) const {
		return shown.rewardItem2Name == u"shirt_item" ? SHIRT : PANTS;
	}
};

TEST_F(ActivityRewardTests, ShownBeforeIsWhatIsGiven) {
	const auto shown = Shown();
	EXPECT_GE(shown.rewardMoney, 10);
	EXPECT_LE(shown.rewardMoney, 1000);
	// The items in LOT order: the hat, then the shirt or the pants
	EXPECT_EQ(shown.rewardItem1Name, u"hat_item");
	EXPECT_EQ(shown.rewardItem1Image, u"..\\textures\\ui\\inventory\\hats\\hat.dds");
	EXPECT_EQ(shown.rewardItem1StackSize, 1);
	EXPECT_TRUE(shown.rewardItem2Name == u"shirt_item" || shown.rewardItem2Name == u"pants_item");
	EXPECT_EQ(shown.rewardItem2Image, u""); // no render component
	EXPECT_EQ(shown.rewardItem2StackSize, 1);

	const auto coinsBefore = characterComponent->GetCoins();
	Distribute();
	EXPECT_EQ(characterComponent->GetCoins() - coinsBefore, shown.rewardMoney);
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
	EXPECT_EQ(inventory->GetLotCount(SecondItem(shown)), 1u);
	EXPECT_EQ(inventory->GetLotCount(SecondItem(shown) == SHIRT ? PANTS : SHIRT), 0u);
}

// The original race script gives the reward first and shows it after
TEST_F(ActivityRewardTests, ShownAfterIsWhatWasGiven) {
	const auto coinsBefore = characterComponent->GetCoins();
	Distribute();
	const auto shown = Shown();
	EXPECT_EQ(characterComponent->GetCoins() - coinsBefore, shown.rewardMoney);
	EXPECT_EQ(inventory->GetLotCount(SecondItem(shown)), 1u);
	// Asking again shows the same
	const auto again = Shown();
	EXPECT_EQ(again.rewardMoney, shown.rewardMoney);
	EXPECT_EQ(again.rewardItem2Name, shown.rewardItem2Name);
}

// A reward is given once: giving again rolls a new one
TEST_F(ActivityRewardTests, GivingAgainGivesANewRoll) {
	Distribute();
	Distribute();
	EXPECT_EQ(inventory->GetLotCount(HAT), 2u);
	EXPECT_EQ(inventory->GetLotCount(SHIRT) + inventory->GetLotCount(PANTS), 2u);
}

// Joining the activity again drops the old roll
TEST_F(ActivityRewardTests, RejoiningDropsTheRoll) {
	GameMessages::AddActivityUser add;
	add.target = ACTIVITY;
	add.userID = PLAYER;
	activity->HandleMsg(add);
	Distribute();
	GameMessages::RemoveActivityUser remove;
	remove.target = ACTIVITY;
	remove.userID = PLAYER;
	activity->HandleMsg(remove);
	activity->HandleMsg(add);
	const auto coinsBefore = characterComponent->GetCoins();
	const auto shown = Shown();
	Distribute();
	// The new roll is the one given (one more hat, and the coins shown)
	EXPECT_EQ(inventory->GetLotCount(HAT), 2u);
	EXPECT_EQ(characterComponent->GetCoins() - coinsBefore, shown.rewardMoney);
}

// No reward row for the rating: nothing shown, nothing given
TEST_F(ActivityRewardTests, NoRewardShowsAndGivesNothing) {
	std::erase_if(CDClientManager::GetEntriesMutable<CDActivityRewardsTable>(), [this](const CDActivityRewards& row) { return row.objectTemplate == activityID; });
	const auto shown = Shown();
	EXPECT_EQ(shown.rewardMoney, 0);
	EXPECT_EQ(shown.rewardItem1Name, u"");
	EXPECT_EQ(shown.rewardItem1StackSize, 0);
	const auto coinsBefore = characterComponent->GetCoins();
	Distribute();
	EXPECT_EQ(characterComponent->GetCoins(), coinsBefore);
	EXPECT_EQ(inventory->GetLotCount(HAT), 0u);
}

TEST(LootActivityRewardTests, TheHighestRatingNotAboveIsSelected) {
	auto& rows = CDClientManager::GetEntriesMutable<CDActivityRewardsTable>();
	rows.push_back(CDActivityRewards{ .objectTemplate = 97300, .ActivityRewardIndex = 1, .activityRating = 1, .LootMatrixIndex = 1, .CurrencyIndex = 0, .ChallengeRating = 1, .description = "" });
	rows.push_back(CDActivityRewards{ .objectTemplate = 97300, .ActivityRewardIndex = 2, .activityRating = 3, .LootMatrixIndex = 3, .CurrencyIndex = 0, .ChallengeRating = 1, .description = "" });
	rows.push_back(CDActivityRewards{ .objectTemplate = 97301, .ActivityRewardIndex = 3, .activityRating = 2, .LootMatrixIndex = 9, .CurrencyIndex = 0, .ChallengeRating = 1, .description = "" });
	EXPECT_EQ(Loot::SelectActivityReward(97300, 0), nullptr);
	ASSERT_NE(Loot::SelectActivityReward(97300, 2), nullptr);
	EXPECT_EQ(Loot::SelectActivityReward(97300, 2)->LootMatrixIndex, 1u);
	EXPECT_EQ(Loot::SelectActivityReward(97300, 7)->LootMatrixIndex, 3u);
	EXPECT_FALSE(Loot::RollActivityReward(nullptr, 97300, 0).has_value());
	std::erase_if(rows, [](const CDActivityRewards& row) { return row.objectTemplate == 97300 || row.objectTemplate == 97301; });
}
