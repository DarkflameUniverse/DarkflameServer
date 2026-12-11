// Using a mount item (an item of type Mount): in a zone whose ZoneTable mountsAllowed is off the rider's client is told
// so (MountFailureResponse, the client's "you can not use your mount in this zone"); elsewhere the mount control keeps
// the item being ridden and every client hears it (SetMountInventoryID).
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDZoneTableTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "MountControlComponent.h"
#include "MovementMessages.h"
#include "PossessorComponent.h"
#include "dZoneManager.h"
#include "eItemType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

// The zone rows, as the zone manager reads them (CDZoneTableTable.cpp)
namespace CDZoneTableTable {
	extern Table entries;
}

class MountUseTests : public GameDependenciesTest {
protected:
	static constexpr LOT MOUNT = 16684; // the skateboard
	static constexpr uint32_t ITEM_COMPONENT = 96500;
	static constexpr LWOOBJID PLAYER = 0x100000000000000CLL;
	static constexpr LWOMAPID MAP = 1800;

	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	MountControlComponent* mountControl{};
	Item* mount{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		registry.insert_or_assign(static_cast<uint64_t>(MOUNT), ITEM_COMPONENT);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(MOUNT), ITEM_COMPONENT);
		CDItemComponent component{};
		component.id = ITEM_COMPONENT;
		component.itemType = static_cast<uint32_t>(eItemType::MOUNT);
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(ITEM_COMPONENT, component);

		info.lot = 1;
		character = std::make_unique<Character>(1, nullptr);
		player = std::make_unique<Entity>(PLAYER, info);
		// (before the character, so it reads no save)
		auto* const inventory = player->AddComponent<InventoryComponent>(-1);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		player->AddComponent<PossessorComponent>(-1);
		mountControl = player->AddComponent<MountControlComponent>(-1);
		Game::entityManager->_addEntity(player.get());
		mount = new Item(0x1000000000007000LL, MOUNT, inventory->GetInventory(eInventoryType::ITEMS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		CDZoneTableTable::entries.erase(MAP);
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().erase(ITEM_COMPONENT);
		TearDownDependencies();
	}

	void LoadZone(const bool mountsAllowed) {
		CDZoneTable zone{};
		zone.zoneID = MAP;
		zone.mountsAllowed = mountsAllowed;
		zone.petsAllowed = true;
		CDZoneTableTable::entries[MAP] = zone;
		Game::zoneManager->LoadZone(LWOZONEID(MAP, 0, 0));
		Game::zoneManager->ApplyZoneRules(zone);
	}
};

TEST_F(MountUseTests, AZoneWithoutMountsTellsTheRider) {
	LoadZone(false);
	ASSERT_FALSE(Game::zoneManager->GetMountsAllowed());
	const auto sent = Capture([&] { mount->UseNonEquip(mount); });
	const auto failures = SentGameMessages<GameMessages::MountFailureResponse>(sent);
	ASSERT_EQ(failures.size(), 1u);
	EXPECT_EQ(failures[0].target, PLAYER);
	EXPECT_EQ(failures[0].failureReason, GameMessages::MountFailureResponse::ZONE_DISALLOWED);
	EXPECT_TRUE(SentGameMessages<GameMessages::SetMountInventoryID>(sent).empty());
	EXPECT_EQ(mountControl->GetMountInventoryID(), LWOOBJID_EMPTY);
}

TEST_F(MountUseTests, AZoneWithMountsRidesTheItem) {
	LoadZone(true);
	const auto sent = Capture([&] { mount->UseNonEquip(mount); });
	EXPECT_TRUE(SentGameMessages<GameMessages::MountFailureResponse>(sent).empty());
	const auto ids = SentGameMessages<GameMessages::SetMountInventoryID>(sent);
	ASSERT_EQ(ids.size(), 1u);
	EXPECT_EQ(ids[0].target, PLAYER);
	EXPECT_EQ(ids[0].inventoryMountID, mount->GetId());
	EXPECT_EQ(mountControl->GetMountInventoryID(), mount->GetId());
	// The ridden mount item can't be deleted
	EXPECT_FALSE(player->GetComponent<InventoryComponent>()->CanDelete(*mount));
}
