// The components that answer a within shape precondition's CheckWithinBounds: the modular build area (build borders)
// and the property (its plaque)
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDModularBuildComponentTable.h"
#include "CDPropertyTemplateTable.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "ModularBuildComponent.h"
#include "ObjectMessages.h"
#include "PropertyComponent.h"
#include "PropertyManagementComponent.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>

#include <glm/gtc/quaternion.hpp>

class WithinBoundsAnswerTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		propertyTemplates = CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().size();
		modularBuilds = CDClientManager::GetEntriesMutable<CDModularBuildComponentTable>().size();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER)",
			"PropertyEntranceComponent (mapID INTEGER, propertyName TEXT)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}

	void TearDown() override {
		// The tables are shared by every test: take the rows added here out again
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().resize(propertyTemplates);
		CDClientManager::GetEntriesMutable<CDModularBuildComponentTable>().resize(modularBuilds);
		TearDownDependencies();
	}

	size_t propertyTemplates{};
	size_t modularBuilds{};

	static GameMessages::CheckWithinBounds Ask(Entity& object, const NiPoint3& point, const LWOOBJID requesting = LWOOBJID_EMPTY) {
		GameMessages::CheckWithinBounds bounds;
		bounds.target = object.GetObjectID();
		bounds.point = point;
		bounds.requestingObj = requesting;
		bounds.halfExtents = NiPoint3(1.0f, 1.0f, 1.0f);
		EXPECT_TRUE(object.HandleMsg(bounds));
		return bounds;
	}
};

// A build area 4 wide (X) and 20 long (Z), turned a quarter about Y at (100, 0, 100): the point is taken into object
// space, heights ignored, and the reason is always the build boundary line
TEST_F(WithinBoundsAnswerTests, TheBuildAreaFollowsTheObject) {
	info.lot = 4;
	Entity border(0x1000000000009301LL, info);
	auto* const physics = border.AddComponent<ControllablePhysicsComponent>(-1);
	physics->SetPosition(NiPoint3(100.0f, 0.0f, 100.0f));
	physics->SetRotation(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
	auto* const build = border.AddComponent<ModularBuildComponent>(-1);
	build->SetBorder({ NiPoint3(2.0f, 0.0f, -10.0f), NiPoint3(2.0f, 0.0f, 10.0f), NiPoint3(-2.0f, 0.0f, 10.0f), NiPoint3(-2.0f, 0.0f, -10.0f) });

	auto bounds = Ask(border, NiPoint3(108.0f, 50.0f, 100.0f)); // along the area's length once turned, high up
	EXPECT_TRUE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_BUILD_BOUNDARY]");
	EXPECT_TRUE(bounds.wasAbleToCheckBounds);

	bounds = Ask(border, NiPoint3(100.0f, 0.0f, 108.0f)); // across it
	EXPECT_FALSE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_BUILD_BOUNDARY]");
}

// The car garage's border (component 5, an octagon of radius 24) read from its row's xml
TEST_F(WithinBoundsAnswerTests, TheBorderComesFromTheRowsXml) {
	CDModularBuildComponent garage;
	CDModularBuildComponentTable::ParseXml(R"(<ModularBuild><Placement>
       <Border>
         <Point x="23.978"      y="0"  z="-7.447"  />
         <Point x="22.247"      y="0"  z="11.691"  />
         <Point x="7.490"      y="0"  z="24.000"  />
         <Point x="-11.648"      y="0"  z="22.270"  />
         <Point x="-23.957"      y="0"  z="7.513"  />
         <Point x="-22.226"      y="0"  z="-11.625"  />
         <Point x="-7.470"      y="0"  z="-23.934"  />
         <Point x="11.669"      y="0"  z="-22.204"  />
       </Border></Placement></ModularBuild>)", garage);
	ASSERT_EQ(garage.border.size(), 8u);
	EXPECT_EQ(garage.border[0], NiPoint3(23.978f, 0.0f, -7.447f));
	EXPECT_EQ(garage.border[7], NiPoint3(11.669f, 0.0f, -22.204f));
	garage.id = 98500;
	CDClientManager::GetEntriesMutable<CDModularBuildComponentTable>().push_back(garage);

	info.lot = 8044;
	Entity border(0x1000000000009302LL, info);
	border.AddComponent<ControllablePhysicsComponent>(-1)->SetPosition(NiPoint3(-50.0f, 3.0f, 20.0f));
	auto* const build = border.AddComponent<ModularBuildComponent>(98500);
	EXPECT_EQ(build->GetBorder().size(), 8u);
	EXPECT_TRUE(Ask(border, NiPoint3(-50.0f, 3.0f, 20.0f)).bInBounds);
	EXPECT_TRUE(Ask(border, NiPoint3(-30.0f, 3.0f, 20.0f)).bInBounds);
	EXPECT_FALSE(Ask(border, NiPoint3(-20.0f, 3.0f, 20.0f)).bInBounds);
}

// The property plaque: the requesting item has to be the owner's (or be the owner), then the box around the point has
// to be inside the property's path, under its build height when height is included
TEST_F(WithinBoundsAnswerTests, ThePropertyChecksTheOwnerThenItsBorder) {
	constexpr LWOOBJID OWNER = 0x1000000000009310LL;
	constexpr LOT HAT = 6086;
	CDClientDatabase::ExecuteDML("INSERT INTO PropertyTemplate (id, mapID, path) VALUES (25302, 1, '10 0 10 -10 0 10 -10 0 -10 10 0 -10');");
	CDPropertyTemplate row{};
	row.id = 25302;
	row.mapID = 1;
	row.maxBuildHeight = 16.0f;
	row.sizecode = 2;
	CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().push_back(row);
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(HAT), 98600u);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(HAT), 98600u);
	CDItemComponent hatComponent{};
	hatComponent.id = 98600;
	hatComponent.stackSize = 1;
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(98600u, hatComponent);
	registry.insert_or_assign(1ULL, 0);

	info.lot = 1;
	auto* const owner = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, OWNER);
	auto* const inventory = owner->AddComponent<InventoryComponent>(-1);
	auto* const hat = new Item(0x1000000000009311LL, HAT, inventory->GetInventory(eInventoryType::ITEMS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);

	info.lot = 3315;
	Entity plaque(0x1000000000009312LL, info);
	auto* const management = plaque.AddComponent<PropertyManagementComponent>(-1);
	plaque.AddComponent<PropertyComponent>(-1);

	// Nobody owns it yet
	auto bounds = Ask(plaque, NiPoint3(0.0f, 1.0f, 0.0f), hat->GetId());
	EXPECT_FALSE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_OWN_PROPERTY]");

	management->SetOwnerId(OWNER);
	bounds = Ask(plaque, NiPoint3(0.0f, 1.0f, 0.0f), hat->GetId());
	EXPECT_TRUE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_PROPERTY_BOUNDARY]");
	EXPECT_TRUE(Ask(plaque, NiPoint3(0.0f, 1.0f, 0.0f), OWNER).bInBounds); // the owner itself

	// Someone else's item
	bounds = Ask(plaque, NiPoint3(0.0f, 1.0f, 0.0f), 0x1000000000009399LL);
	EXPECT_FALSE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_OWN_PROPERTY]");

	// Outside the path, and the box over its edge
	bounds = Ask(plaque, NiPoint3(30.0f, 1.0f, 0.0f), hat->GetId());
	EXPECT_FALSE(bounds.bInBounds);
	EXPECT_EQ(bounds.altMessage, u"%[PRECONDITION_PROPERTY_BOUNDARY]");
	EXPECT_FALSE(Ask(plaque, NiPoint3(9.5f, 1.0f, 0.0f), hat->GetId()).bInBounds);

	// Height only when it is asked for
	EXPECT_TRUE(Ask(plaque, NiPoint3(0.0f, 100.0f, 0.0f), hat->GetId()).bInBounds);
	GameMessages::CheckWithinBounds high;
	high.target = plaque.GetObjectID();
	high.point = NiPoint3(0.0f, 100.0f, 0.0f);
	high.requestingObj = hat->GetId();
	high.halfExtents = NiPoint3(1.0f, 1.0f, 1.0f);
	high.bIncludeHeight = true;
	plaque.HandleMsg(high);
	EXPECT_FALSE(high.bInBounds);
}
