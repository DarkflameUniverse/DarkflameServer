// Updates of a player's blocks (character, inventory, level, possessor) against live serializations from the 2014
// captures: for the same state, what the component writes must be the live bits. Each live sample names its capture
// and packet.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "LevelProgressionComponent.h"
#include "PlayerForcedMovementComponent.h"
#include "PossessorComponent.h"
#include "RailActivatorComponent.h"
#include "ReplicaLiveBits.h"
#include "User.h"
#include "eGameActivity.h"
#include "eLootSourceType.h"
#include "eReplicaComponentType.h"

using namespace ReplicaLiveBits;

class ReplicaLivePlayerTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	// An item as the CDClient has it (1.10.64 values)
	static void RegisterItem(const LOT lot, const std::string& equipLocation, const int32_t itemType, const bool isBOE) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.equipLocation = equipLocation;
		component.itemType = itemType;
		component.isBOE = isBOE;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}
};

// Live (GruntMonkey, first time starting, idx 276, the whole update 270524102a0200000000): starting a quick build.
// The forced movement block (not on a rail, billboard shown) and the character's current-activity block (activity 1),
// the GM and social blocks left out. Live wrote the forced movement block with every current-activity change (999 of
// 999) and never without one.
TEST_F(ReplicaLivePlayerTest, CharacterCurrentActivityIsLive) {
	User user(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
	Character character(1, &user);
	info.lot = 1;
	Entity player(1152921510474967041, info);
	player.SetCharacter(&character);
	character.SetEntity(&player);
	auto* const forcedMovement = player.AddComponent<PlayerForcedMovementComponent>(-1);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	Serialized(*forcedMovement);
	Serialized(*component);

	component->SetCurrentActivity(eGameActivity::QUICKBUILDING);
	EXPECT_EQ(Serialized(*forcedMovement), "101");
	EXPECT_EQ(Serialized(*component), FromHex("404000000", 35));
	EXPECT_EQ(Serialized(*forcedMovement), "0");
	EXPECT_EQ(Serialized(*component), "000");
	player.SetCharacter(nullptr);
}

// Live (CheekyMonkey, Nimbus Station Ninjago treasure hunter, idx 17266, the whole update 27ed38103a0000000000): a
// player put on a rail. The forced movement block (on the rail, billboard shown) with the current-activity block,
// unchanged (0).
TEST_F(ReplicaLivePlayerTest, RailRiderIsLive) {
	User user(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
	Character character(1, &user);
	info.lot = 1;
	Entity player(1152921509022574082, info);
	player.SetCharacter(&character);
	character.SetEntity(&player);
	auto* const forcedMovement = player.AddComponent<PlayerForcedMovementComponent>(-1);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	Serialized(*forcedMovement);
	Serialized(*component);

	RailActivatorComponent::SetRiderOnRail(player, true);
	EXPECT_EQ(Serialized(*forcedMovement), "111");
	EXPECT_EQ(Serialized(*component), FromHex("400000000", 35));
	EXPECT_EQ(Serialized(*forcedMovement), "0");
	EXPECT_EQ(Serialized(*component), "000");
	player.SetCharacter(nullptr);
}

// Live (same capture, idx 263): the new character's starting clothes put on. Both bind on equip, so bound; the shirt
// from slot 0 and the pants from slot 1 of the items bag (no inventory type written), one each; no model transforms.
TEST_F(ReplicaLivePlayerTest, InventoryEquippedListIsLive) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
	RegisterItem(4601, "chest", 15, true); // Sand Green Shirt 9
	RegisterItem(2513, "legs", 7, true); // Medium Blue Pants
	info.lot = 1;
	CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	Entity player(1152921510474967041, info);
	auto* const inventory = player.AddComponent<InventoryComponent>(-1);
	Character character(1, nullptr);
	player.SetCharacter(&character);
	player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS)->InitializeStatisticsFromString("");
	Serialized(*inventory);

	auto* const bag = inventory->GetInventory(eInventoryType::ITEMS);
	auto* const shirt = new Item(1152921510474967043, 4601, bag, 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	auto* const pants = new Item(1152921510474967044, 2513, bag, 1, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	inventory->EquipItem(shirt);
	inventory->EquipItem(pants);
	EXPECT_EQ(Serialized(*inventory), FromHex("8100000001b4622e808000087c888000202000000208d188ba02000021a212000080800000404008", 318));
	EXPECT_EQ(Serialized(*inventory), "00");
	player.SetCharacter(nullptr);
}

// Live (GruntMonkey, Avant Gardens flags, idx 47503): level 7 reached.
TEST_F(ReplicaLivePlayerTest, LevelIsLive) {
	info.lot = 1;
	Entity player(1152921510436607007, info);
	auto* const level = player.AddComponent<LevelProgressionComponent>(-1);
	Serialized(*level);
	level->SetLevel(7);
	EXPECT_EQ(Serialized(*level), FromHex("838000000", 33));
	EXPECT_EQ(Serialized(*level), "0");
}

// Live (CheekyMonkey, Crux Prime, idx 36476): mounting. The possessed object and possessable type 1 (attached, visible).
TEST_F(ReplicaLivePlayerTest, PossessorMountIsLive) {
	info.lot = 1;
	Entity player(1152921507004579166, info);
	auto* const possessor = player.AddComponent<PossessorComponent>(-1);
	Serialized(*possessor);
	possessor->SetPossessable(288300744896033967);
	possessor->SetPossessableType(ePossessionType::ATTACHED_VISIBLE);
	EXPECT_EQ(Serialized(*possessor), FromHex("ebcd008000100001004", 74));
	EXPECT_EQ(Serialized(*possessor), "0");
}
