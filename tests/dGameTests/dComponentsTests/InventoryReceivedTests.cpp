#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDLootMatrixTable.h"
#include "CDPackageComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "PlayerMessages.h"
#include "ReceivedMsg.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The inventory messages a client sends to its player are handled by the player's InventoryComponent (and
// PickupCurrency by its CharacterComponent), and only when the player that sent them is the target.
class InventoryReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LOT HAT = 1000;
	static constexpr LOT BRICK = 1001;
	static constexpr LOT PACKAGE = 2998;
	static constexpr uint32_t PACKAGE_COMPONENT = 97000;
	static constexpr uint32_t LOOT_MATRIX = 97001;
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other; // another player, whose messages must not act on the first
	std::unique_ptr<Character> character;
	InventoryComponent* inventory{};
	CharacterComponent* characterComponent{};
	LWOOBJID nextId = 0x7000;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		RegisterLot(HAT, "hair");
		RegisterLot(BRICK, "");
		RegisterLot(PACKAGE, "");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::PACKAGE) << 32 | static_cast<uint64_t>(PACKAGE), PACKAGE_COMPONENT);
		CDClientManager::GetEntriesMutable<CDPackageComponentTable>().push_back({ PACKAGE_COMPONENT, LOOT_MATRIX, 0 });
		CDClientManager::GetEntriesMutable<CDLootMatrixTable>()[LOOT_MATRIX] = {}; // an empty package

		info.lot = 1; // a player
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		entity = std::make_unique<Entity>(PLAYER, info);
		inventory = entity->AddComponent<InventoryComponent>(-1);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		characterComponent = entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->InitializeStatisticsFromString("");
		other = std::make_unique<Entity>(PLAYER + 1, info);
		Game::entityManager->_addEntity(entity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDPackageComponentTable>().clear();
		CDClientManager::GetEntriesMutable<CDLootMatrixTable>().erase(LOOT_MATRIX);
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const std::string& equipLocation) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.equipLocation = equipLocation;
		component.stackSize = 999;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	Item* Give(const LOT lot, const eInventoryType type, const uint32_t slot, const uint32_t count = 1) {
		return new Item(nextId++, lot, inventory->GetInventory(type), slot, count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	void Equipped(const Item& item) {
		inventory->UpdateSlot(item.GetInfo().equipLocation, { item.GetId(), item.GetLot(), item.GetCount(), item.GetSlot() });
	}

	// Delivers a message to the player as a client at the player's address sending it as `sender` (nullptr: an
	// address with no player), the way Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity* const sender) {
		msg.target = PLAYER;
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return entity->HandleMsg(event);
	}

	// Whether the item's save entry says it is equipped (the build mode push is not saved as equipped)
	bool SavedEquipped(const LWOOBJID id) {
		tinyxml2::XMLDocument doc;
		doc.Parse("<obj><inv><bag/><items/></inv></obj>");
		inventory->WriteSaveData(doc);
		for (auto* bag = doc.FirstChildElement("obj")->FirstChildElement("inv")->FirstChildElement("items")->FirstChildElement("in"); bag; bag = bag->NextSiblingElement("in")) {
			for (auto* element = bag->FirstChildElement("i"); element; element = element->NextSiblingElement("i")) {
				if (element->Int64Attribute("id") == id) return element->BoolAttribute("eq");
			}
		}
		ADD_FAILURE() << "item " << id << " was not saved";
		return false;
	}

	std::vector<GameMessages::UseItemResult> UseResults(const std::function<void()>& action) {
		const auto sent = SentGameMessages<GameMessages::UseItemResult>(Capture(action));
		return sent;
	}
};

TEST_F(InventoryReceivedTests, EquipInventory) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	GameMessages::EquipInventory msg;
	msg.itemToEquip = hat->GetId();

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_FALSE(hat->IsEquipped());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_TRUE(hat->IsEquipped());
}

TEST_F(InventoryReceivedTests, UnEquipInventory) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	Equipped(*hat);
	GameMessages::UnEquipInventory msg;
	msg.itemToUnequip = hat->GetId();

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_TRUE(hat->IsEquipped());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_FALSE(hat->IsEquipped());
}

TEST_F(InventoryReceivedTests, RemoveItemFromInventory) {
	auto* const bricks = Give(BRICK, eInventoryType::BRICKS, 0, 5);
	GameMessages::RemoveItemFromInventory msg;
	msg.bConfirmed = true;
	msg.iObjID = bricks->GetId();
	msg.iStackCount = 2;
	msg.eLootTypeSource = 0;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(bricks->GetCount(), 5u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(bricks->GetCount(), 3u);
}

TEST_F(InventoryReceivedTests, MoveItemInInventory) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	GameMessages::MoveItemInInventory msg;
	msg.iObjID = hat->GetId();
	msg.inventoryType = eInventoryType::ITEMS;
	msg.destInvType = eInventoryType::INVALID;
	msg.slot = 4;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(hat->GetSlot(), 0u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(hat->GetSlot(), 4u);
}

TEST_F(InventoryReceivedTests, MoveItemBetweenInventoryTypes) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	GameMessages::MoveItemBetweenInventoryTypes msg;
	msg.inventoryTypeA = eInventoryType::ITEMS;
	msg.inventoryTypeB = eInventoryType::VAULT_ITEMS;
	msg.objectID = hat->GetId();

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::VAULT_ITEMS)->GetLotCount(HAT), 0u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::VAULT_ITEMS)->GetLotCount(HAT), 1u);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetLotCount(HAT), 0u);
}

TEST_F(InventoryReceivedTests, RequestMoveItemBetweenInventoryTypes) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	GameMessages::RequestMoveItemBetweenInventoryTypes msg;
	msg.itemID = hat->GetId();
	msg.invTypeSrc = eInventoryType::ITEMS;
	msg.invTypeDst = eInventoryType::VAULT_ITEMS;

	// A wrong sender gets no answer and moves nothing
	bool handled = true;
	auto sent = Capture([&] { handled = Deliver(msg, other.get()); });
	EXPECT_FALSE(handled);
	EXPECT_TRUE(SentGameMessages<GameMessages::ResponseMoveItemBetweenInventoryTypes>(sent).empty());
	EXPECT_EQ(inventory->GetInventory(eInventoryType::VAULT_ITEMS)->GetLotCount(HAT), 0u);

	sent = Capture([&] { handled = Deliver(msg, entity.get()); });
	EXPECT_TRUE(handled);
	const auto responses = SentGameMessages<GameMessages::ResponseMoveItemBetweenInventoryTypes>(sent);
	ASSERT_EQ(responses.size(), 1u);
	EXPECT_EQ(responses[0].response, eReponseMoveItemBetweenInventoryTypeCode::SUCCESS);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::VAULT_ITEMS)->GetLotCount(HAT), 1u);

	// The same inventory both ways is refused
	msg.invTypeDst = eInventoryType::ITEMS;
	sent = Capture([&] { Deliver(msg, entity.get()); });
	const auto refused = SentGameMessages<GameMessages::ResponseMoveItemBetweenInventoryTypes>(sent);
	ASSERT_EQ(refused.size(), 1u);
	EXPECT_EQ(refused[0].response, eReponseMoveItemBetweenInventoryTypeCode::FAIL_GENERIC);
}

TEST_F(InventoryReceivedTests, MoveInventoryBatch) {
	Give(BRICK, eInventoryType::BRICKS, 0, 5);
	GameMessages::MoveInventoryBatch msg;
	msg.srcBag = eInventoryType::BRICKS;
	msg.dstBag = eInventoryType::BRICKS_IN_BBB;
	msg.moveLOT = BRICK;
	msg.count = 3;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::BRICKS)->GetLotCount(BRICK), 5u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::BRICKS)->GetLotCount(BRICK), 2u);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::BRICKS_IN_BBB)->GetLotCount(BRICK), 3u);
}

TEST_F(InventoryReceivedTests, PushAndPopEquippedItemsState) {
	GameMessages::PushEquippedItemsState push;
	GameMessages::PopEquippedItemsState pop;
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	Equipped(*hat);

	// Pushed: what is equipped afterwards is not saved as equipped
	EXPECT_FALSE(Deliver(push, other.get()));
	EXPECT_TRUE(Deliver(push, entity.get()));
	auto* const second = Give(HAT, eInventoryType::ITEMS, 1);
	Equipped(*second);
	EXPECT_FALSE(SavedEquipped(second->GetId()));

	// Popped: back to what was pushed. A wrong sender leaves the pushed state
	EXPECT_FALSE(Deliver(pop, other.get()));
	EXPECT_FALSE(SavedEquipped(second->GetId()));
	EXPECT_TRUE(Deliver(pop, entity.get()));
	EXPECT_TRUE(hat->IsEquipped());
	EXPECT_FALSE(second->IsEquipped());
}

TEST_F(InventoryReceivedTests, ResyncEquipment) {
	GameMessages::ResyncEquipment msg;
	const auto equipmentSent = [&] {
		RakNet::BitStream stream;
		inventory->Serialize(stream, false);
		bool sent = false;
		EXPECT_TRUE(stream.Read(sent));
		return sent;
	};
	equipmentSent(); // the first serialization carries it
	EXPECT_FALSE(equipmentSent());

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(equipmentSent());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_TRUE(equipmentSent());
}

TEST_F(InventoryReceivedTests, ClientItemConsumed) {
	auto* const package = Give(PACKAGE, eInventoryType::ITEMS, 0);
	GameMessages::ClientItemConsumed msg;
	msg.item = package->GetId();

	bool handled = true;
	EXPECT_TRUE(UseResults([&] { handled = Deliver(msg, other.get()); }).empty());
	EXPECT_FALSE(handled);
	EXPECT_EQ(UseResults([&] { handled = Deliver(msg, entity.get()); }).size(), 1u);
	EXPECT_TRUE(handled);
}

TEST_F(InventoryReceivedTests, UseNonEquipmentItem) {
	auto* const package = Give(PACKAGE, eInventoryType::ITEMS, 0, 2);
	GameMessages::UseNonEquipmentItem msg;
	msg.itemToUse = package->GetId();

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(package->GetCount(), 2u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(package->GetCount(), 1u);
}

TEST_F(InventoryReceivedTests, SetConsumableItem) {
	GameMessages::SetConsumableItem msg;
	msg.itemTemplateID = 4321;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(inventory->GetConsumable(), LOT_NULL);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(inventory->GetConsumable(), 4321);
}

TEST_F(InventoryReceivedTests, UpdateInventoryGroup) {
	GameMessages::UpdateInventoryGroup msg;
	msg.action = "ADD";
	msg.groupID = "user_group1";
	msg.groupName = u"first";
	msg.inventoryType = eInventoryType::BRICKS;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_TRUE(inventory->GetGroups().find(eInventoryType::BRICKS) == inventory->GetGroups().end() || inventory->GetGroups().at(eInventoryType::BRICKS).empty());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	ASSERT_EQ(inventory->GetGroups().at(eInventoryType::BRICKS).size(), 1u);
}

TEST_F(InventoryReceivedTests, UpdateInventoryGroupContents) {
	GameMessages::UpdateInventoryGroup add;
	add.action = "ADD";
	add.groupID = "user_group1";
	add.groupName = u"first";
	add.inventoryType = eInventoryType::BRICKS;
	ASSERT_TRUE(Deliver(add, entity.get()));

	GameMessages::UpdateInventoryGroupContents msg;
	msg.action = "ADD";
	msg.groupID = "user_group1";
	msg.inventoryType = eInventoryType::BRICKS;
	msg.lot = 3001;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_TRUE(inventory->GetGroups().at(eInventoryType::BRICKS).at(0).lots.empty());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(inventory->GetGroups().at(eInventoryType::BRICKS).at(0).lots.size(), 1u);
}

TEST_F(InventoryReceivedTests, PickupItemFromAClientPicksItUpForTheSenderOnly) {
	characterComponent->GetDroppedLoot()[0x500] = { 0x500, HAT, 1, 0 };
	GameMessages::PickupItem msg;
	msg.lootID = 0x500;
	msg.lootOwnerID = PLAYER;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(inventory->GetLotCount(HAT), 0u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
}

TEST_F(InventoryReceivedTests, PickupItemFromTheServerForgetsOrPicksUp) {
	auto& dropped = characterComponent->GetDroppedLoot();
	dropped[0x501] = { 0x501, HAT, 1, 0 };
	dropped[0x502] = { 0x502, HAT, 1, 0 };

	// A team member picked up loot owned by someone else: it is no longer ours
	GameMessages::PickupItem forgotten;
	forgotten.lootID = 0x501;
	forgotten.lootOwnerID = PLAYER + 1;
	GameMessages::PickupItemEvent forgottenEvent(forgotten);
	EXPECT_TRUE(entity->HandleMsg(forgottenEvent));
	EXPECT_EQ(dropped.count(0x501), 0u);
	EXPECT_EQ(inventory->GetLotCount(HAT), 0u);

	// Loot owned by this player is picked up
	GameMessages::PickupItem own;
	own.lootID = 0x502;
	own.lootOwnerID = PLAYER;
	GameMessages::PickupItemEvent ownEvent(own);
	EXPECT_TRUE(entity->HandleMsg(ownEvent));
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
}

// (Adding the coins needs a character loaded from a save, which these tests do not have: they check the handler
// is the player's CharacterComponent and that another player's message is turned away before touching the coins.)
TEST_F(InventoryReceivedTests, PickupCurrencyIsHandledByTheSendersCharacterOnly) {
	characterComponent->SetDroppedCoins(100);
	GameMessages::PickupCurrency msg;
	msg.currency = 60;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_EQ(character->GetCoins(), 0);
	EXPECT_EQ(characterComponent->GetDroppedCoins(), 100u);

	// The sender's own message reaches the component (nothing to add for no coins)
	msg.currency = 0;
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetDroppedCoins(), 100u);
}

// The dispatcher's path: a message from an address with no player reaches the handlers and is turned away
TEST_F(InventoryReceivedTests, ReceivedMessageFromAnAddressWithNoPlayerIsTurnedAway) {
	auto* const hat = Give(HAT, eInventoryType::ITEMS, 0);
	GameMessages::Received<GameMessages::EquipInventory> received;
	received.target = PLAYER;
	received.itemToEquip = hat->GetId();
	received.Handle(*entity, ClientAddress());
	EXPECT_FALSE(hat->IsEquipped());
}
