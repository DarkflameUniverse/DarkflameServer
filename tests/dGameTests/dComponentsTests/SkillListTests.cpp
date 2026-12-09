#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <algorithm>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDObjectSkillsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "PossessableComponent.h"
#include "SkillComponent.h"
#include "SkillMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The skills a client may start for an object (SkillComponent::GetClientSkills / IsClientSkill), from each source
// the 2014 captures showed clients casting: the object's own ObjectSkills, the skills equipped items gave a player
// (sent with AddSkill), and the use skill of an item the cast names.
class SkillListTests : public GameDependenciesTest {
protected:
	static constexpr LOT SWORD = 990101; // special_r, equip skill SWORD_SKILL
	static constexpr LOT HAT = 990102; // hair, equip skill HAT_SKILL
	static constexpr LOT POTION = 990103; // consumable (cast type 3)
	static constexpr LOT SHOVEL = 990104; // used, not consumed (cast type 4)
	static constexpr LOT CAR = 990105;
	static constexpr LOT ENEMY = 990106;
	static constexpr uint32_t SWORD_SKILL = 990201;
	static constexpr uint32_t SWORD_BUFF = 990202; // cast by the server on equip (cast type 1)
	static constexpr uint32_t HAT_SKILL = 990203;
	static constexpr uint32_t POTION_SKILL = 990204;
	static constexpr uint32_t SHOVEL_SKILL = 990205;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	InventoryComponent* inventory{};
	SkillComponent* skills{};
	LWOOBJID nextId = 0x1000000000007000LL;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		RegisterLot(SWORD, "special_r");
		RegisterLot(HAT, "hair");
		RegisterLot(POTION, "");
		RegisterLot(SHOVEL, "");
		auto& objectSkills = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>();
		objectSkills.push_back({ 1, 1, 0, 0 }); // the player's default skill
		objectSkills.push_back({ SWORD, SWORD_SKILL, 0, 0 });
		objectSkills.push_back({ SWORD, SWORD_BUFF, 1, 0 });
		objectSkills.push_back({ HAT, HAT_SKILL, 0, 0 });
		objectSkills.push_back({ POTION, POTION_SKILL, 3, 0 });
		objectSkills.push_back({ SHOVEL, SHOVEL_SKILL, 4, 0 });
		objectSkills.push_back({ CAR, 583, 0, 0 });
		objectSkills.push_back({ CAR, 594, 0, 0 });
		objectSkills.push_back({ ENEMY, 990206, 0, 0 });
		objectSkills.push_back({ ENEMY, 990207, 0, 0 });

		info.lot = 1; // a player
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(0x1000000000000001LL, info);
		inventory = player->AddComponent<InventoryComponent>(-1); // before the character, so it doesn't load a save
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		skills = player->AddComponent<SkillComponent>(-1);
	}

	void TearDown() override {
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		auto& objectSkills = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>();
		std::erase_if(objectSkills, [](const CDObjectSkills& entry) { return entry.objectTemplate == 1 || entry.objectTemplate >= SWORD; });
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const std::string& equipLocation) {
		const auto componentID = static_cast<uint32_t>(lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.equipLocation = equipLocation;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	Item* Give(const LOT lot, const uint32_t count = 1) {
		auto* const bag = inventory->GetInventory(eInventoryType::ITEMS);
		return new Item(nextId++, lot, bag, static_cast<uint32_t>(bag->GetItems().size()), count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	std::unique_ptr<Entity> Make(const LWOOBJID id, const LOT lot) {
		info.lot = lot;
		auto entity = std::make_unique<Entity>(id, info);
		entity->AddComponent<SkillComponent>(-1);
		return entity;
	}
};

// LOT 1's ObjectSkills: the default skill every player has with nothing equipped
TEST_F(SkillListTests, APlayerHasItsDefaultSkill) {
	EXPECT_EQ(skills->GetClientSkills(), std::set<uint32_t>({ 1 }));
}

// An equipped item's skill is the player's while it is equipped (the skill the server announces with AddSkill); its
// equip buffs are cast by the server, not the client
TEST_F(SkillListTests, EquippedItemsGiveTheirSkills) {
	inventory->AddItemSkills(SWORD);
	inventory->AddItemSkills(HAT);
	EXPECT_EQ(skills->GetClientSkills(), std::set<uint32_t>({ 1, SWORD_SKILL, HAT_SKILL }));
	EXPECT_FALSE(skills->IsClientSkill(SWORD_BUFF));

	inventory->RemoveItemSkills(SWORD);
	EXPECT_EQ(skills->GetClientSkills(), std::set<uint32_t>({ 1, HAT_SKILL }));
	inventory->RemoveItemSkills(HAT);
	EXPECT_EQ(skills->GetClientSkills(), std::set<uint32_t>({ 1 }));
}

// A GM's /setskillslot puts the skill in a slot the same way
TEST_F(SkillListTests, ASkillSetInASlotIsThePlayers) {
	EXPECT_FALSE(skills->IsClientSkill(990300));
	ASSERT_TRUE(inventory->SetSkill(4, 990300));
	EXPECT_TRUE(skills->IsClientSkill(990300));
}

// A car's skills are its own ObjectSkills (cast for the car while the player drives it), and so are an enemy's
TEST_F(SkillListTests, ACarAndAnEnemyHaveTheirObjectSkills) {
	const auto car = Make(0x1000000000000010LL, CAR);
	EXPECT_EQ(car->GetComponent<SkillComponent>()->GetClientSkills(), std::set<uint32_t>({ 583, 594 }));
	const auto enemy = Make(0x1000000000000020LL, ENEMY);
	EXPECT_EQ(enemy->GetComponent<SkillComponent>()->GetClientSkills(), std::set<uint32_t>({ 990206, 990207 }));
}

// A consumable's or a used item's skill, when the cast names that item and the item is the player's
TEST_F(SkillListTests, AnItemsUseSkillWhenTheCastNamesTheItem) {
	auto* const potion = Give(POTION, 2);
	auto* const shovel = Give(SHOVEL);
	auto* const sword = Give(SWORD);
	EXPECT_TRUE(skills->IsClientSkill(POTION_SKILL, potion->GetId()));
	EXPECT_TRUE(skills->IsClientSkill(SHOVEL_SKILL, shovel->GetId()));
	EXPECT_FALSE(skills->IsClientSkill(POTION_SKILL)); // no item named
	EXPECT_FALSE(skills->IsClientSkill(POTION_SKILL, shovel->GetId())); // not that item's skill
	EXPECT_FALSE(skills->IsClientSkill(SWORD_SKILL, sword->GetId())); // an equip skill, not a use skill
	EXPECT_FALSE(skills->IsClientSkill(POTION_SKILL, 0x1000000000009999LL)); // not the player's item
	EXPECT_FALSE(skills->GetClientSkills().contains(POTION_SKILL));
}

// Live clients send ClientItemConsumed in the same batch as the cast, sometimes first: the last item consumed still
// counts once it is gone
TEST_F(SkillListTests, AConsumedItemStillCountsForItsCast) {
	const auto potionID = Give(POTION)->GetId();
	GameMessages::ClientItemConsumed consumed;
	consumed.item = potionID;
	inventory->OnClientItemConsumed(consumed);
	ASSERT_EQ(inventory->FindItemById(potionID), nullptr);
	EXPECT_TRUE(skills->IsClientSkill(POTION_SKILL, potionID));
}

// Casts copied from the 2014 captures, as the client sent them: each is cast only when its source is the caster's
class SkillListCaptureTests : public SkillListTests {
protected:
	static constexpr LOT KNIGHT_WEAPON = 7391; // equip skill 476
	static constexpr LOT POTION_OF_IMAGINATION = 2998; // consumable, skill 519
	static constexpr LOT RACING_CAR = 8092;

	void SetUp() override {
		SkillListTests::SetUp();
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		RegisterLot(KNIGHT_WEAPON, "special_r");
		RegisterLot(POTION_OF_IMAGINATION, "");
		auto& objectSkills = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>();
		objectSkills.push_back({ KNIGHT_WEAPON, 476, 0, 0 });
		objectSkills.push_back({ POTION_OF_IMAGINATION, 519, 3, 0 });
		objectSkills.push_back({ RACING_CAR, 583, 0, 0 });
		objectSkills.push_back({ RACING_CAR, 594, 0, 0 });
	}

	void TearDown() override {
		std::erase_if(CDClientManager::GetEntriesMutable<CDObjectSkillsTable>(), [](const CDObjectSkills& entry) {
			return entry.objectTemplate == KNIGHT_WEAPON || entry.objectTemplate == POTION_OF_IMAGINATION || entry.objectTemplate == RACING_CAR;
		});
		SkillListTests::TearDown();
	}

	// Whether the client's start, sent by the player's client to target, was cast (its handle not skipped)
	static bool Casts(GameMessages::StartSkill start, Entity& target, Entity& sender) {
		start.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<GameMessages::StartSkill> event(start);
		event.sysAddr = ClientAddress();
		event.sender = &sender;
		EXPECT_TRUE(target.HandleMsg(event));
		return !target.GetComponent<SkillComponent>()->IsSkippedClientHandle(start.uiSkillHandle);
	}
};

// The default skill, with nothing equipped (starting on the Venture Explorer)
TEST_F(SkillListCaptureTests, DefaultSkill) {
	const auto start = FromLiveClientCapture<GameMessages::StartSkill>(
		"53040005000000001f147b5b010000107700000000000000000002000000000000000000000000000000001a000000020000000200000001000000000200000101000000");
	ASSERT_EQ(start.skillID, 1u);
	EXPECT_TRUE(Casts(start, *player, *player));
}

// A weapon's skill (Knight Weapon 1 in Forbidden Valley): cast while it is equipped, not after
TEST_F(SkillListCaptureTests, EquippedWeapon) {
	const auto start = FromLiveClientCapture<GameMessages::StartSkill>(
		"53040005000000001f147b5b010000107700000000000000000002000000000000000000000000000000002000000002000000020000000c0000000e000001b802000105000000");
	ASSERT_EQ(start.skillID, 476u);
	EXPECT_FALSE(Casts(start, *player, *player));
	inventory->AddItemSkills(KNIGHT_WEAPON);
	EXPECT_TRUE(Casts(start, *player, *player));
	inventory->RemoveItemSkills(KNIGHT_WEAPON);
	EXPECT_FALSE(Casts(start, *player, *player));
}

// Drinking a Potion of Imagination: the cast names the potion, which was consumed in the same batch
TEST_F(SkillListCaptureTests, Consumable) {
	const auto start = FromLiveClientCapture<GameMessages::StartSkill>(
		"53040005000000001f147b5b010000107700452bebd8804000041030000000f8a3dad8080000847c51ed6c0400004200000000000000000000000000000000000000000e0400015c000000");
	ASSERT_EQ(start.skillID, 519u);
	EXPECT_FALSE(Casts(start, *player, *player)); // not the player's item

	auto* const bag = inventory->GetInventory(eInventoryType::ITEMS);
	new Item(start.consumableItemID, POTION_OF_IMAGINATION, bag, 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	GameMessages::ClientItemConsumed consumed;
	consumed.item = start.consumableItemID;
	inventory->OnClientItemConsumed(consumed);
	EXPECT_TRUE(Casts(start, *player, *player));
}

// A racing car's skill, sent to the car the player drives; the player itself has no such skill
TEST_F(SkillListCaptureTests, RacingCar) {
	const auto start = FromLiveClientCapture<GameMessages::StartSkill>(
		"530400050000000010ba01000040000477000085d00800020000276ee40400010000120000000000000000000000000000000018000000980040000000004000002020a404000101000000");
	ASSERT_EQ(start.skillID, 594u);
	const auto car = Make(start.target, RACING_CAR);
	car->AddComponent<PossessableComponent>(-1)->SetPossessor(player->GetObjectID());
	EXPECT_TRUE(Casts(start, *car, *player));
	EXPECT_FALSE(Casts(start, *player, *player));
}
