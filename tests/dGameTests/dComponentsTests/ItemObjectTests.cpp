#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDObjectSkillsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "FactionTriggerComponent.h"
#include "GameMessages.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "ScriptComponent.h"
#include "ZoneMessages.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <tinyxml2.h>

// Item objects: an inventory item's own game object, kept by its owner's inventory and never sent to a client. It
// hears of the item being equipped, unequipped and used, and its faction trigger component (72) keeps the stat
// triggers its scripts add.

using namespace GameMessageTestUtils;

class ItemObjectTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LOT PLAIN = 2632; // hair, no item object
	static constexpr LOT TRIGGER = 12099; // a back item with a faction trigger
	static constexpr LOT OTHER_TRIGGER = 8605; // the same slot, also with a faction trigger
	static constexpr LOT ASSEMBLY = 9001; // module assembly: keeps its object (not the rocket, which equips at a launchpad)
	static constexpr LOT PROPERTY = 3315; // property: keeps its object
	static constexpr LOT CONSUMABLE = 4000; // a consumable (skill cast on type 3)

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	InventoryComponent* inventory{};
	FactionTriggerComponent* playerTrigger{};
	LWOOBJID nextId = 0x1000000000008000LL;
	size_t registrySize{};
	size_t itemSize{};
	size_t skillsSize{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Factions (faction INTEGER, enemyList TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		skillsSize = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>().size();
		RegisterLot(PLAIN, "hair");
		RegisterLot(TRIGGER, "back", { eReplicaComponentType::FACTION_TRIGGER });
		RegisterLot(OTHER_TRIGGER, "back", { eReplicaComponentType::FACTION_TRIGGER });
		RegisterLot(ASSEMBLY, "Extra_1", { eReplicaComponentType::MODULE_ASSEMBLY });
		RegisterLot(PROPERTY, "Extra_2", { eReplicaComponentType::PROPERTY });
		RegisterLot(CONSUMABLE, "", { eReplicaComponentType::FACTION_TRIGGER });

		info.lot = 1;
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		playerTrigger = player->AddComponent<FactionTriggerComponent>(-1);
		playerTrigger->Startup();
		Game::entityManager->_addEntity(player.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		auto& skills = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>();
		skills.resize(skillsSize);
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const std::string& equipLocation, const std::vector<eReplicaComponentType>& extra = {}) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		for (const auto type : extra) registry.insert_or_assign(static_cast<uint64_t>(type) << 32 | static_cast<uint64_t>(lot), 1);
		CDItemComponent component{};
		component.id = componentID;
		component.equipLocation = equipLocation;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	Item* Give(const LOT lot, const uint32_t count = 1) {
		auto* const bag = inventory->GetInventory(eInventoryType::ITEMS);
		return new Item(nextId++, lot, bag, static_cast<uint32_t>(bag->GetItems().size()), count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	// Every message the item object hears, in order
	static std::shared_ptr<std::vector<MessageType::Game>> Record(Entity& object) {
		auto heard = std::make_shared<std::vector<MessageType::Game>>();
		using enum MessageType::Game;
		for (const auto id : { CHANGE_OBJECT_WORLD_STATE, EQUIP_ITEM, UN_EQUIP_ITEM, ITEM_EQUIPPED, EQUIPPED_ITEM_STARTUP,
			FACTION_TRIGGER_ITEM_EQUIPPED, FACTION_TRIGGER_ITEM_UNEQUIPPED }) {
			object.RegisterMsg(id, [heard](GameMessages::GameMsg& msg) { heard->push_back(msg.msgId); return false; });
		}
		return heard;
	}

	static GameMessages::CheckTriggersAndFireIfNeeded Check(const int32_t stat, const int32_t oldValue, const int32_t value, const int32_t total) {
		GameMessages::CheckTriggersAndFireIfNeeded check;
		check.target = PLAYER;
		check.triggerType = stat;
		check.param1 = oldValue;
		check.param2 = value;
		check.param3 = total;
		return check;
	}

	static GameMessages::AddStatTrigger Trigger(const std::string& name, const eStatTriggerStat stat, const eStatTriggerOperator op, const int32_t value, const bool percent = false) {
		GameMessages::AddStatTrigger add;
		add.Name = name;
		add.Stat = stat;
		add.Operator = op;
		add.Value = value;
		add.IsPercent = percent;
		return add;
	}
};

// The message IDs the item object hears, as the client numbers them
TEST_F(ItemObjectTests, MessageIdsAreTheClients) {
	using enum MessageType::Game;
	EXPECT_EQ(static_cast<uint32_t>(EQUIP_ITEM), 234u);
	EXPECT_EQ(static_cast<uint32_t>(UN_EQUIP_ITEM), 235u);
	EXPECT_EQ(static_cast<uint32_t>(USE_UNIQUE_ITEM), 789u);
	EXPECT_EQ(static_cast<uint32_t>(ITEM_EQUIPPED), 1052u);
	EXPECT_EQ(static_cast<uint32_t>(ADD_STAT_TRIGGER), 1244u);
	EXPECT_EQ(static_cast<uint32_t>(ADD_STAT_TRIGGER_CHILD), 1245u);
	EXPECT_EQ(static_cast<uint32_t>(STAT_EVENT_TRIGGERED), 1247u);
	EXPECT_EQ(static_cast<uint32_t>(EQUIPPED_ITEM_STARTUP), 1397u);
	EXPECT_EQ(static_cast<uint32_t>(FACTION_TRIGGER_ITEM_EQUIPPED), 1400u);
	EXPECT_EQ(static_cast<uint32_t>(FACTION_TRIGGER_ITEM_UNEQUIPPED), 1401u);
}

TEST_F(ItemObjectTests, APlainItemHasNoObject) {
	auto* const hat = Give(PLAIN);
	hat->Equip();
	EXPECT_EQ(inventory->GetItemObject(hat->GetId()), nullptr);
	EXPECT_FALSE(InventoryComponent::NeedsItemObject(PLAIN));
	EXPECT_TRUE(InventoryComponent::NeedsItemObject(TRIGGER));
	EXPECT_TRUE(InventoryComponent::NeedsItemObject(ASSEMBLY));
	EXPECT_TRUE(InventoryComponent::NeedsItemObject(PROPERTY));
}

TEST_F(ItemObjectTests, TheObjectIsTheItemsOwnAndOwnedByThePlayer) {
	auto* const pack = Give(TRIGGER);
	auto* const object = inventory->LoadItemObject(*pack);
	ASSERT_NE(object, nullptr);
	EXPECT_EQ(object->GetObjectID(), pack->GetId());
	EXPECT_EQ(object->GetLOT(), TRIGGER);
	EXPECT_TRUE(object->IsInventoryItemObject());
	EXPECT_EQ(object->GetOwner(), player.get());
	EXPECT_NE(object->GetComponent<FactionTriggerComponent>(), nullptr);
	EXPECT_EQ(object->GetVar<LWOOBJID>(u"owner"), PLAYER);
	EXPECT_TRUE(object->GetVar<bool>(u"inInventory"));
	// Loading again reuses it
	EXPECT_EQ(inventory->LoadItemObject(*pack), object);
}

// Nothing of the item object reaches a client: not on its own, not with everything else
TEST_F(ItemObjectTests, TheObjectIsNeverConstructed) {
	auto* const pack = Give(TRIGGER);
	pack->Equip();
	auto* const object = inventory->GetItemObject(pack->GetId());
	ASSERT_NE(object, nullptr);
	const auto packets = Capture([&] {
		Game::entityManager->ConstructEntity(object, UNASSIGNED_SYSTEM_ADDRESS);
		Game::entityManager->ConstructEntity(object, ClientAddress());
		Game::entityManager->SerializeEntity(object);
	});
	EXPECT_TRUE(packets.empty());
	EXPECT_EQ(object->GetNetworkId(), 0);
}

TEST_F(ItemObjectTests, EquipOrder) {
	auto* const pack = Give(TRIGGER);
	auto* const object = inventory->LoadItemObject(*pack);
	ASSERT_NE(object, nullptr);
	const auto heard = Record(*object);
	pack->Equip();
	using enum MessageType::Game;
	// The faction trigger answers ItemEquipped (before the scripts hear it) with FactionTriggerItemEquipped
	const std::vector<MessageType::Game> expected = { CHANGE_OBJECT_WORLD_STATE, EQUIP_ITEM, FACTION_TRIGGER_ITEM_EQUIPPED, ITEM_EQUIPPED };
	EXPECT_EQ(*heard, expected);
	EXPECT_TRUE(object->GetComponent<FactionTriggerComponent>()->IsEquipped());
}

TEST_F(ItemObjectTests, ItemEquippedNamesThePlayerAndTheReplacedItem) {
	auto* const first = Give(TRIGGER);
	auto* const second = Give(OTHER_TRIGGER);
	first->Equip();
	auto* const object = inventory->LoadItemObject(*second);
	ASSERT_NE(object, nullptr);
	GameMessages::ItemEquipped heard;
	object->RegisterMsg(MessageType::Game::ITEM_EQUIPPED, [&heard](GameMessages::GameMsg& msg) {
		heard = static_cast<GameMessages::ItemEquipped&>(msg);
		return false;
	});
	second->Equip();
	EXPECT_TRUE(heard.bIsEquipped);
	EXPECT_EQ(heard.playerID, PLAYER);
	EXPECT_EQ(heard.otherObjectID, first->GetId());
}

TEST_F(ItemObjectTests, UnequipOrderAndTheDelete) {
	auto* const pack = Give(TRIGGER);
	pack->Equip();
	auto* const object = inventory->GetItemObject(pack->GetId());
	ASSERT_NE(object, nullptr);
	const auto heard = Record(*object);
	pack->UnEquip();
	using enum MessageType::Game;
	const std::vector<MessageType::Game> expected = { CHANGE_OBJECT_WORLD_STATE, UN_EQUIP_ITEM, FACTION_TRIGGER_ITEM_UNEQUIPPED, ITEM_EQUIPPED };
	EXPECT_EQ(*heard, expected);
	EXPECT_FALSE(object->GetComponent<FactionTriggerComponent>()->IsEquipped());

	// The delete waits a second (a timer starts on the next frame)
	player->Update(0.0f);
	player->Update(0.5f);
	EXPECT_EQ(inventory->GetItemObject(pack->GetId()), object);
	player->Update(0.6f);
	EXPECT_EQ(inventory->GetItemObject(pack->GetId()), nullptr);
}

TEST_F(ItemObjectTests, EquippingAgainBeforeTheDeleteKeepsTheObject) {
	auto* const pack = Give(TRIGGER);
	pack->Equip();
	auto* const object = inventory->GetItemObject(pack->GetId());
	pack->UnEquip();
	player->Update(0.0f);
	player->Update(0.5f);
	pack->Equip();
	player->Update(2.0f);
	EXPECT_EQ(inventory->GetItemObject(pack->GetId()), object);
}

TEST_F(ItemObjectTests, ModuleAssemblyAndPropertyItemsKeepTheirObject) {
	for (const auto lot : { ASSEMBLY, PROPERTY }) {
		auto* const item = Give(lot);
		item->Equip();
		auto* const object = inventory->GetItemObject(item->GetId());
		ASSERT_NE(object, nullptr) << lot;
		item->UnEquip();
		player->Update(0.0f);
		player->Update(2.0f);
		EXPECT_EQ(inventory->GetItemObject(item->GetId()), object) << lot;
	}
}

TEST_F(ItemObjectTests, AnItemLeavingTheInventoryTakesItsObject) {
	auto* const item = Give(ASSEMBLY);
	item->Equip();
	const auto id = item->GetId();
	ASSERT_NE(inventory->GetItemObject(id), nullptr);
	item->SetCount(0);
	EXPECT_EQ(inventory->GetItemObject(id), nullptr);
}

// Already equipped when the player is added to the world: startup, then the inventory is ready
TEST_F(ItemObjectTests, EquippedItemsStartWithThePlayer) {
	auto* const pack = Give(TRIGGER);
	inventory->UpdateSlot(pack->GetInfo().equipLocation, { pack->GetId(), pack->GetLot(), pack->GetCount(), pack->GetSlot() });
	ASSERT_EQ(inventory->GetItemObject(pack->GetId()), nullptr);
	EXPECT_FALSE(inventory->IsInventoryReady());
	inventory->StartEquippedItems();
	EXPECT_TRUE(inventory->IsInventoryReady());
	auto* const object = inventory->GetItemObject(pack->GetId());
	ASSERT_NE(object, nullptr);
	EXPECT_TRUE(object->GetComponent<FactionTriggerComponent>()->IsEquipped());
}

TEST_F(ItemObjectTests, UseGoesToTheItemObjectFirst) {
	auto* const item = Give(CONSUMABLE);
	auto* const object = inventory->LoadItemObject(*item);
	ASSERT_NE(object, nullptr);
	LWOOBJID user = LWOOBJID_EMPTY;
	object->RegisterMsg(MessageType::Game::USE_UNIQUE_ITEM, [&user](GameMessages::GameMsg& msg) {
		auto& use = static_cast<GameMessages::UseUniqueItem&>(msg);
		user = use.objIDUser;
		use.bHandledAsUnique = true;
		return true;
	});
	const auto packets = Capture([&] { item->UseNonEquip(item); });
	EXPECT_EQ(user, PLAYER);
	// Handled by the object: nothing more
	EXPECT_TRUE(SentGameMessageIds(packets).empty());
	// An unequipped item's object goes again after the use
	player->Update(0.0f);
	player->Update(1.1f);
	EXPECT_EQ(inventory->GetItemObject(item->GetId()), nullptr);
}

// An unhandled use is the client's to consume: the server sends no ConsumeClientItem
TEST_F(ItemObjectTests, AnUnhandledUseSendsNoConsume) {
	auto* const item = Give(CONSUMABLE);
	const auto packets = Capture([&] { item->UseNonEquip(item); });
	for (const auto id : SentGameMessageIds(packets)) EXPECT_NE(id, MessageType::Game::CONSUME_CLIENT_ITEM);
	EXPECT_EQ(item->GetCount(), 1u);
}

// The client's ClientItemConsumed takes one consumable
TEST_F(ItemObjectTests, ClientItemConsumedTakesOne) {
	CDClientManager::GetEntriesMutable<CDObjectSkillsTable>().push_back({ static_cast<uint32_t>(CONSUMABLE), 100, 3, 0 });
	auto* const item = Give(CONSUMABLE, 2);
	EXPECT_TRUE(item->Consume());
	EXPECT_EQ(item->GetCount(), 1u);
}

TEST_F(ItemObjectTests, EveryOperator) {
	using enum eStatTriggerOperator;
	const auto holds = [](const eStatTriggerOperator op, const int32_t stat) {
		return FactionTriggerComponent::Holds({ "t", eStatTriggerStat::HEALTH, op, 5, false }, stat, 10);
	};
	EXPECT_TRUE(holds(EQUAL, 5));
	EXPECT_FALSE(holds(EQUAL, 4));
	EXPECT_TRUE(holds(NOT_EQUAL, 4));
	EXPECT_FALSE(holds(NOT_EQUAL, 5));
	EXPECT_TRUE(holds(GREATER, 6));
	EXPECT_FALSE(holds(GREATER, 5));
	EXPECT_TRUE(holds(GREATER_EQUAL, 5));
	EXPECT_FALSE(holds(GREATER_EQUAL, 4));
	EXPECT_TRUE(holds(LESS, 4));
	EXPECT_FALSE(holds(LESS, 5));
	EXPECT_TRUE(holds(LESS_EQUAL, 5));
	EXPECT_FALSE(holds(LESS_EQUAL, 6));
	EXPECT_FALSE(holds(INVALID_OPER, 5));
	EXPECT_FALSE(holds(static_cast<eStatTriggerOperator>(7), 5));
}

TEST_F(ItemObjectTests, PercentTriggers) {
	const FactionTriggerComponent::StatTrigger quarter{ "t", eStatTriggerStat::ARMOR, eStatTriggerOperator::EQUAL, 25, true };
	EXPECT_TRUE(FactionTriggerComponent::Holds(quarter, 5, 20));
	// Truncated: 7 of 27 is 25.9
	EXPECT_TRUE(FactionTriggerComponent::Holds(quarter, 7, 27));
	EXPECT_FALSE(FactionTriggerComponent::Holds(quarter, 6, 20));
	// No total: never
	EXPECT_FALSE(FactionTriggerComponent::Holds(quarter, 0, 0));
	const FactionTriggerComponent::StatTrigger none{ "t", eStatTriggerStat::ARMOR, eStatTriggerOperator::LESS_EQUAL, 100, true };
	EXPECT_FALSE(FactionTriggerComponent::Holds(none, 0, 0));
	EXPECT_FALSE(FactionTriggerComponent::Holds(none, 0, -5));
}

TEST_F(ItemObjectTests, TriggersAreUniqueByNameAndStat) {
	auto* const pack = Give(TRIGGER);
	auto* const object = inventory->LoadItemObject(*pack);
	ASSERT_NE(object, nullptr);
	auto* const trigger = object->GetComponent<FactionTriggerComponent>();
	auto add = Trigger("Low", eStatTriggerStat::HEALTH, eStatTriggerOperator::LESS, 3);
	object->HandleMsg(add);
	add = Trigger("Low", eStatTriggerStat::HEALTH, eStatTriggerOperator::LESS, 5);
	object->HandleMsg(add);
	ASSERT_EQ(trigger->GetStatTriggers().size(), 1u);
	EXPECT_EQ(trigger->GetStatTriggers()[0].value, 5);
	add = Trigger("Low", eStatTriggerStat::IMAGINATION, eStatTriggerOperator::LESS, 1);
	object->HandleMsg(add);
	EXPECT_EQ(trigger->GetStatTriggers().size(), 2u);
	// The owner checks it on its stat changes, once
	const std::vector<LWOOBJID> children = { pack->GetId() };
	EXPECT_EQ(playerTrigger->GetStatTriggerChildren(), children);
}

TEST_F(ItemObjectTests, AStatEventIsPostedToTheItemWhileTheConditionHolds) {
	auto* const pack = Give(TRIGGER);
	pack->Equip();
	inventory->StartEquippedItems();
	auto* const object = inventory->GetItemObject(pack->GetId());
	ASSERT_NE(object, nullptr);
	auto add = Trigger("Low Health", eStatTriggerStat::HEALTH, eStatTriggerOperator::LESS, 3);
	object->HandleMsg(add);
	std::vector<GameMessages::StatEventTriggered> events;
	object->RegisterMsg(MessageType::Game::STAT_EVENT_TRIGGERED, [&events](GameMessages::GameMsg& msg) {
		events.push_back(static_cast<GameMessages::StatEventTriggered&>(msg));
		return true;
	});

	auto check = Check(1, 4, 2, 10);
	player->HandleMsg(check);
	// Posted, not at once (a timer starts on the next frame)
	object->Update(0.0f);
	EXPECT_TRUE(events.empty());
	object->Update(1.0f);
	ASSERT_EQ(events.size(), 1u);
	EXPECT_EQ(events[0].target, pack->GetId());
	EXPECT_EQ(events[0].Sender, pack->GetId());
	EXPECT_EQ(events[0].Parent, PLAYER);
	EXPECT_EQ(events[0].Name, "Low Health");
	EXPECT_EQ(events[0].Stat, eStatTriggerStat::HEALTH);
	EXPECT_EQ(events[0].OldValue, 4);
	EXPECT_EQ(events[0].StatValue, 2);
	EXPECT_EQ(events[0].TotalValue, 10);

	// Every change while it holds, not only the crossing
	check = Check(1, 2, 1, 10);
	player->HandleMsg(check);
	object->Update(0.0f);
	object->Update(1.0f);
	EXPECT_EQ(events.size(), 2u);

	// Not when it doesn't hold, nor for another stat
	check = Check(1, 1, 5, 10);
	player->HandleMsg(check);
	check = Check(2, 5, 1, 10);
	player->HandleMsg(check);
	object->Update(0.0f);
	object->Update(1.0f);
	EXPECT_EQ(events.size(), 2u);

	// Not once unequipped
	pack->UnEquip();
	check = Check(1, 5, 1, 10);
	player->HandleMsg(check);
	object->Update(0.0f);
	object->Update(1.0f);
	EXPECT_EQ(events.size(), 2u);
}

TEST_F(ItemObjectTests, NoStatEventsBeforeTheInventoryIsReady) {
	auto* const pack = Give(TRIGGER);
	pack->Equip();
	auto* const object = inventory->GetItemObject(pack->GetId());
	ASSERT_NE(object, nullptr);
	auto add = Trigger("Low Health", eStatTriggerStat::HEALTH, eStatTriggerOperator::LESS, 3);
	object->HandleMsg(add);
	int32_t events = 0;
	object->RegisterMsg(MessageType::Game::STAT_EVENT_TRIGGERED, [&events](GameMessages::GameMsg&) { ++events; return true; });
	auto check = Check(1, 4, 2, 10);
	player->HandleMsg(check);
	object->Update(0.0f);
	object->Update(1.0f);
	EXPECT_EQ(events, 0);
}

namespace {
	// A C++ item script: acts on the item's owner when the faction trigger tells it of the equipped state
	class FactionHookScript : public CppScripts::Script {
	public:
		std::vector<std::pair<bool, LWOOBJID>> calls;
		void OnFactionTriggerItemEquipped(Entity* itemOwner, LWOOBJID) override { calls.emplace_back(true, itemOwner->GetObjectID()); }
		void OnFactionTriggerItemUnequipped(Entity* itemOwner, LWOOBJID) override { calls.emplace_back(false, itemOwner->GetObjectID()); }
	};
}

TEST_F(ItemObjectTests, TheFactionTriggerTellsTheCppItemScripts) {
	auto* const pack = Give(TRIGGER);
	auto* const object = inventory->LoadItemObject(*pack);
	ASSERT_NE(object, nullptr);
	FactionHookScript script;
	object->AddComponent<ScriptComponent>(-1)->SetScript(&script);
	pack->Equip();
	pack->UnEquip();
	const std::vector<std::pair<bool, LWOOBJID>> expected = { { true, PLAYER }, { false, PLAYER } };
	EXPECT_EQ(script.calls, expected);
	// Only on a change: a second ItemEquipped(false) says nothing
	GameMessages::ItemEquipped again;
	again.target = object->GetObjectID();
	object->HandleMsg(again);
	EXPECT_EQ(script.calls.size(), 2u);
	object->GetComponent<ScriptComponent>()->SetScript(CppScripts::GetInvalidScript());
}

// The item objects add nothing to the save
TEST_F(ItemObjectTests, TheSaveIsUnchanged) {
	auto* const pack = Give(TRIGGER);
	inventory->UpdateSlot(pack->GetInfo().equipLocation, { pack->GetId(), pack->GetLot(), pack->GetCount(), pack->GetSlot() });
	const auto save = [&] {
		tinyxml2::XMLDocument doc;
		doc.Parse("<obj><inv><bag/><items/></inv></obj>");
		inventory->WriteSaveData(doc);
		tinyxml2::XMLPrinter printer;
		doc.Print(&printer);
		return std::string(printer.CStr());
	};
	const auto before = save();
	inventory->StartEquippedItems();
	ASSERT_NE(inventory->GetItemObject(pack->GetId()), nullptr);
	EXPECT_EQ(save(), before);
}
