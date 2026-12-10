// The charxml <inv> element: bag sizes, items with every attribute, the selected consumable and the inventories that are
// not saved; written, read back, and read from saves that lack parts of it.
#include "GameDependencies.h"

#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDModularBuildComponentTable.h"
#include "Character.h"
#include "Database.h"
#include "GameDatabase/TestSQL/TestSQLDatabase.h"
#include "Entity.h"
#include "Inventory.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>

class InventoryLoadXmlTests : public GameDependenciesTest {
protected:
	static constexpr LOT HAT = 1100;
	static constexpr LOT BRICK = 1101;

	std::unique_ptr<Entity> entity;
	InventoryComponent* inventory{};

	void SetUp() override {
		SetUpDependencies();
		RegisterLot(HAT, 1);
		RegisterLot(BRICK, 0);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		entity = std::make_unique<Entity>(70, info);
		inventory = entity->AddComponent<InventoryComponent>(-1);
	}

	void TearDown() override {
		entity.reset();
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const uint32_t stack) {
		const auto componentID = static_cast<uint32_t>(98000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = stack;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	static void Parse(tinyxml2::XMLDocument& doc, const std::string& xml) {
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
	}

	static const tinyxml2::XMLElement* Items(const tinyxml2::XMLDocument& doc) {
		return doc.FirstChildElement("obj")->FirstChildElement("inv")->FirstChildElement("items");
	}

	// The saved <i> of an item
	static const tinyxml2::XMLElement* SavedItem(const tinyxml2::XMLDocument& doc, const LWOOBJID id) {
		for (const auto* bag = Items(doc)->FirstChildElement("in"); bag; bag = bag->NextSiblingElement("in")) {
			for (const auto* item = bag->FirstChildElement("i"); item; item = item->NextSiblingElement("i")) {
				if (item->Int64Attribute("id") == id) return item;
			}
		}
		return nullptr;
	}

	static constexpr const char* Save = R"(<obj><inv csl="1100"><bag><b t="0" m="30"/><b t="1" m="40"/></bag><items nn="1"><in t="0"><i l="1100" id="1152921508000000001" s="3" c="1" b="1" eq="0" sk="0" parent="0"/><i l="1101" id="1152921508000000002" s="4" c="25" b="0" eq="0" sk="1152921508000000009" parent="1152921508000000001"/></in></items></inv></obj>)";
};

TEST_F(InventoryLoadXmlTests, ItemsLoadWithEveryAttribute) {
	tinyxml2::XMLDocument doc;
	Parse(doc, Save);
	inventory->LoadXml(doc);

	const auto* const items = inventory->GetInventory(eInventoryType::ITEMS);
	ASSERT_NE(items, nullptr);
	EXPECT_EQ(items->GetSize(), 30u);
	const auto* const hat = items->FindItemById(1152921508000000001LL);
	ASSERT_NE(hat, nullptr);
	EXPECT_EQ(hat->GetLot(), HAT);
	EXPECT_EQ(hat->GetSlot(), 3u);
	EXPECT_EQ(hat->GetCount(), 1u);
	EXPECT_TRUE(hat->GetBound());
	const auto* const brick = items->FindItemById(1152921508000000002LL);
	ASSERT_NE(brick, nullptr);
	EXPECT_EQ(brick->GetCount(), 25u);
	EXPECT_FALSE(brick->GetBound());
	EXPECT_EQ(brick->GetSubKey(), 1152921508000000009LL);
	EXPECT_EQ(brick->GetParent(), 1152921508000000001LL);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::VAULT_ITEMS)->GetSize(), 40u);
	EXPECT_EQ(inventory->GetConsumable(), 1100);
}

TEST_F(InventoryLoadXmlTests, LoadedItemsAreSavedAsTheyWere) {
	tinyxml2::XMLDocument doc;
	Parse(doc, Save);
	inventory->LoadXml(doc);
	inventory->WriteSaveData(doc);

	EXPECT_STREQ(doc.FirstChildElement("obj")->FirstChildElement("inv")->Attribute("csl"), "1100");
	const auto* const hat = SavedItem(doc, 1152921508000000001LL);
	ASSERT_NE(hat, nullptr);
	EXPECT_EQ(hat->IntAttribute("l"), HAT);
	EXPECT_EQ(hat->IntAttribute("s"), 3);
	EXPECT_EQ(hat->IntAttribute("c"), 1);
	EXPECT_TRUE(hat->BoolAttribute("b"));
	EXPECT_FALSE(hat->BoolAttribute("eq"));
	const auto* const brick = SavedItem(doc, 1152921508000000002LL);
	ASSERT_NE(brick, nullptr);
	EXPECT_EQ(brick->IntAttribute("l"), BRICK);
	EXPECT_EQ(brick->IntAttribute("c"), 25);
	EXPECT_EQ(brick->Int64Attribute("sk"), 1152921508000000009LL);
	EXPECT_EQ(brick->Int64Attribute("parent"), 1152921508000000001LL);

	// Every bag is written with its size, the ones the save had and the others at their default
	const auto* bag = doc.FirstChildElement("obj")->FirstChildElement("inv")->FirstChildElement("bag")->FirstChildElement("b");
	ASSERT_NE(bag, nullptr);
	std::map<int, int> sizes;
	for (; bag; bag = bag->NextSiblingElement("b")) sizes[bag->IntAttribute("t")] = bag->IntAttribute("m");
	EXPECT_EQ(sizes.at(0), 30);
	EXPECT_EQ(sizes.at(1), 40);
	EXPECT_FALSE(sizes.contains(static_cast<int>(eInventoryType::VENDOR_BUYBACK)));
	EXPECT_FALSE(sizes.contains(static_cast<int>(eInventoryType::ITEM_SETS)));

	// The written save loads into another inventory the same
	Entity next(71, info);
	auto* const loaded = next.AddComponent<InventoryComponent>(-1);
	loaded->LoadXml(doc);
	const auto* const loadedBrick = loaded->GetInventory(eInventoryType::ITEMS)->FindItemById(1152921508000000002LL);
	ASSERT_NE(loadedBrick, nullptr);
	EXPECT_EQ(loadedBrick->GetCount(), 25u);
	EXPECT_EQ(loadedBrick->GetSlot(), 4u);
	EXPECT_EQ(loadedBrick->GetSubKey(), 1152921508000000009LL);
	EXPECT_EQ(loaded->GetConsumable(), 1100);
}

// A save with no <inv> loads nothing and gains no inventory (only the pet element, which is written always)
TEST_F(InventoryLoadXmlTests, SaveWithoutTheElementLoadsNothing) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj v="1"/>)");
	inventory->LoadXml(doc);
	inventory->WriteSaveData(doc);
	tinyxml2::XMLPrinter printer(nullptr, true);
	doc.Print(&printer);
	// (<pet> is the pet control's, not the inventory's)
	EXPECT_STREQ(printer.CStr(), R"(<obj v="1"/>)");
}

// A save with no csl (before the selected consumable was saved) selects nothing
TEST_F(InventoryLoadXmlTests, MissingConsumableSelectsNothing) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag><b t="0" m="20"/></bag><items/></inv></obj>)");
	inventory->LoadXml(doc);
	EXPECT_EQ(inventory->GetConsumable(), LOT_NULL);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetSize(), 20u);
}

// A bag holding more than its saved size grows to hold them
TEST_F(InventoryLoadXmlTests, BagGrowsToItsItems) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag><b t="0" m="1"/></bag><items><in t="0"><i l="1100" id="1152921508000000011" s="0" c="1" b="0" eq="0" sk="0"/><i l="1100" id="1152921508000000012" s="1" c="1" b="0" eq="0" sk="0"/></in></items></inv></obj>)");
	inventory->LoadXml(doc);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::ITEMS)->GetItems().size(), 2u);
	EXPECT_GE(inventory->GetInventory(eInventoryType::ITEMS)->GetSize(), 2u);
}

// The buy back list and the item sets are never saved
TEST_F(InventoryLoadXmlTests, TransferInventoriesAreNotSaved) {
	auto* const buyback = inventory->GetInventory(eInventoryType::VENDOR_BUYBACK);
	ASSERT_NE(buyback, nullptr);
	buyback->SetSize(10);
	new Item(1152921508000000021LL, HAT, buyback, 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag/><items/></inv></obj>)");
	inventory->WriteSaveData(doc);
	EXPECT_EQ(SavedItem(doc, 1152921508000000021LL), nullptr);
}

// An item's extra settings (<x>) come back as they were saved, and an item without any gains none
TEST_F(InventoryLoadXmlTests, ItemConfigRoundTrips) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag><b t="0" m="20"/></bag><items><in t="0"><i l="1100" id="1152921508000000031" s="0" c="1" b="0" eq="0" sk="0"><x ma="0:1:4719+1:4720"/></i><i l="1100" id="1152921508000000032" s="1" c="1" b="0" eq="0" sk="0"/></in></items></inv></obj>)");
	inventory->LoadXml(doc);
	inventory->WriteSaveData(doc);
	const auto* const configured = SavedItem(doc, 1152921508000000031LL);
	ASSERT_NE(configured, nullptr);
	ASSERT_NE(configured->FirstChildElement("x"), nullptr);
	EXPECT_STREQ(configured->FirstChildElement("x")->Attribute("ma"), "0:1:4719+1:4720");
	const auto* const plain = SavedItem(doc, 1152921508000000032LL);
	ASSERT_NE(plain, nullptr);
	EXPECT_EQ(plain->FirstChildElement("x"), nullptr);
}

namespace {
	// Fills the stack below the caller with a pattern, so a variable that is read before it is set shows a wrong value
	// instead of the zero a clean stack happens to give
	[[gnu::noinline]] void DirtyTheStack() {
		volatile unsigned char scratch[4096];
		for (auto& byte : scratch) byte = 0xAB;
	}
}

// An item or bag attribute the save leaves out reads as what a fresh one has (it was read uninitialised): the item
// still loads, with the attributes it does have
TEST_F(InventoryLoadXmlTests, MissingItemAttributesTakeTheDefaults) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag><b/></bag><items><in><i l="1100" id="1152921508000000041"/></in></items></inv></obj>)");
	DirtyTheStack();
	inventory->LoadXml(doc);

	const auto* const items = inventory->GetInventory(eInventoryType::ITEMS);
	ASSERT_NE(items, nullptr);
	EXPECT_EQ(items->GetSize(), 20u);
	const auto* const item = items->FindItemById(1152921508000000041LL);
	ASSERT_NE(item, nullptr);
	EXPECT_EQ(item->GetLot(), HAT);
	EXPECT_EQ(item->GetSlot(), 0u);
	EXPECT_EQ(item->GetCount(), 1u);
	EXPECT_FALSE(item->GetBound());
	EXPECT_EQ(item->GetSubKey(), LWOOBJID_EMPTY);
	EXPECT_EQ(item->GetParent(), LWOOBJID_EMPTY);
	EXPECT_EQ(inventory->GetEquippedItems().size(), 0u);
}

// The attributes that are there survive the load and the next save, and the item written without the optional ones
// loads the same again
TEST_F(InventoryLoadXmlTests, ItemWithMissingAttributesKeepsWhatItHas) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag><b t="1"/></bag><items><in t="1"><i l="1101" id="1152921508000000042" c="9" b="1"/></in></items></inv></obj>)");
	DirtyTheStack();
	inventory->LoadXml(doc);
	inventory->WriteSaveData(doc);

	const auto* const saved = SavedItem(doc, 1152921508000000042LL);
	ASSERT_NE(saved, nullptr);
	EXPECT_EQ(saved->IntAttribute("l"), BRICK);
	EXPECT_EQ(saved->IntAttribute("c"), 9);
	EXPECT_TRUE(saved->BoolAttribute("b"));
	EXPECT_EQ(saved->IntAttribute("s"), 0);
	EXPECT_FALSE(saved->BoolAttribute("eq"));

	Entity next(72, info);
	auto* const loaded = next.AddComponent<InventoryComponent>(-1);
	loaded->LoadXml(doc);
	const auto* const again = loaded->GetInventory(eInventoryType::VAULT_ITEMS)->FindItemById(1152921508000000042LL);
	ASSERT_NE(again, nullptr);
	EXPECT_EQ(again->GetCount(), 9u);
	EXPECT_TRUE(again->GetBound());
}

// A car saved before builds were recorded gets a build id and a ugc_modular_build row made for the building player
TEST_F(InventoryLoadXmlTests, CarWithoutABuildIdIsRecordedWithItsOwner) {
	constexpr LOT CAR = 8092;
	RegisterLot(CAR, 1);
	CDClientManager::GetEntriesMutable<CDModularBuildComponentTable>().push_back({ .id = 5, .buildType = 6, .createdLOT = CAR, .numberOfParts = 7, .rootPartExampleLOT = 8129 });
	Character owner(4242, nullptr);
	entity->SetCharacter(&owner);
	auto* const db = static_cast<TestSQLDatabase*>(Database::Get());
	db->m_UgcBuilds.clear();

	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><inv><bag/><items><in t="0"><i l="8092" id="1152921508000000011" s="0" c="1" sk="0"><x ma="0:1:8129+1:8130"/></i></in></items></inv></obj>)");
	inventory->LoadXml(doc);

	ASSERT_EQ(db->m_UgcBuilds.size(), 1u);
	EXPECT_EQ(db->m_UgcBuilds[0].creator, 4242u);
	const auto* const car = inventory->GetInventory(eInventoryType::ITEMS)->FindItemById(1152921508000000011LL);
	ASSERT_NE(car, nullptr);
	EXPECT_EQ(car->GetSubKey(), db->m_UgcBuilds[0].id);

	// With nobody to record it for, no row is made and the car keeps no build id
	entity->SetCharacter(nullptr);
	db->m_UgcBuilds.clear();
	Entity other(72, info);
	auto* const otherInventory = other.AddComponent<InventoryComponent>(-1);
	otherInventory->LoadXml(doc);
	EXPECT_TRUE(db->m_UgcBuilds.empty());
}
