// After a world load a player whose account is no GM loses the GM-only items (Inventory::GetAllGMItems); a GM
// account keeps them.
#include "GameDependencies.h"

#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "User.h"
#include "eGameMasterLevel.h"
#include "eItemType.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>

class GmItemStripTests : public GameDependenciesTest {
protected:
	static constexpr LOT GM_HAMMER = 2243;
	static constexpr LOT HAT = 8001;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	InventoryComponent* inventory{};
	LWOOBJID nextId = 0x9000;

	void SetUp() override {
		SetUpDependencies();
		RegisterLot(GM_HAMMER);
		RegisterLot(HAT);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		player = std::make_unique<Entity>(0x1000000000000021LL, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		inventory = player->AddComponent<InventoryComponent>(-1);
		Give(GM_HAMMER);
		Give(HAT);
	}

	void TearDown() override {
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.itemType = static_cast<uint32_t>(eItemType::HAT);
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	void Give(const LOT lot) {
		new Item(nextId++, lot, inventory->GetInventory(eInventoryType::ITEMS), inventory->GetInventory(eInventoryType::ITEMS)->FindEmptySlot(), 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}
};

TEST_F(GmItemStripTests, ACivilianLosesTheGmItems) {
	user->SetMaxGMLevel(eGameMasterLevel::CIVILIAN);
	inventory->RemoveGMItemsUnlessGM();
	EXPECT_EQ(inventory->GetLotCount(GM_HAMMER), 0u);
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
}

TEST_F(GmItemStripTests, AGmKeepsThem) {
	user->SetMaxGMLevel(eGameMasterLevel::FORUM_MODERATOR);
	inventory->RemoveGMItemsUnlessGM();
	EXPECT_EQ(inventory->GetLotCount(GM_HAMMER), 1u);
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
}

// Without a character (not a player) nothing is taken
TEST_F(GmItemStripTests, NoCharacterKeepsThem) {
	player->SetCharacter(nullptr);
	inventory->RemoveGMItemsUnlessGM();
	EXPECT_EQ(inventory->GetLotCount(GM_HAMMER), 1u);
}
