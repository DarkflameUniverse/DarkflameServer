#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PropertyManagementComponent.h"

// A Headspace (the world's PropertyTemplate row has type 3) has no zone script to show the plaque vendor a property
// is rented from: its plaque puts one up where it stands while nobody owns it, and takes it down when it is rented
class HeadspaceVendorTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;
	static constexpr LWOOBJID OWNER = 0x1000000000000001LL;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT);");
		// the test world is map 1
		CDClientDatabase::ExecuteDML("INSERT INTO PropertyTemplate VALUES (25302, 1, '');");
		// the vendor object is made from them
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
		TearDownDependencies();
	}

	static void SetTemplateType(const uint32_t type) {
		CDPropertyTemplate row{};
		row.id = 25302;
		row.mapID = 1;
		row.type = type;
		row.sizecode = 2;
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().push_back(row);
	}

	std::unique_ptr<Entity> MakePlaque() {
		info.lot = 3315;
		info.pos = NiPoint3(-13.5f, 200.0f, 81.7f);
		info.rot = NiQuaternion(0.0f, 0.0f, 1.0f, 0.0f);
		info.settings.Insert<std::u16string>(u"propertyName", u"homespace");
		auto plaque = std::make_unique<Entity>(PLAQUE, info);
		info.settings = {};
		plaque->AddComponent<PropertyManagementComponent>(-1);
		return plaque;
	}
};

TEST_F(HeadspaceVendorTests, AnUnownedHeadspaceGetsAVendorAtThePlaque) {
	SetTemplateType(3);
	auto plaque = MakePlaque();
	auto* const property = plaque->GetComponent<PropertyManagementComponent>();
	property->ShowHeadspaceVendor();

	auto* const vendor = Game::entityManager->GetEntity(property->GetHeadspaceVendor());
	ASSERT_NE(vendor, nullptr);
	EXPECT_EQ(vendor->GetLOT(), PropertyManagementComponent::HeadspaceVendorLot);
	EXPECT_EQ(vendor->GetPosition(), plaque->GetPosition());
	EXPECT_EQ(vendor->GetRotation(), plaque->GetRotation());
	EXPECT_EQ(vendor->GetVarAsString(u"propertyName"), "homespace");
	EXPECT_EQ(Game::entityManager->GetEntitiesInGroup("PropertyVendor").size(), 1u);

	// only one, however often it is asked
	const auto first = property->GetHeadspaceVendor();
	property->ShowHeadspaceVendor();
	EXPECT_EQ(property->GetHeadspaceVendor(), first);

	// rented: it is taken down
	property->RemoveHeadspaceVendor();
	EXPECT_EQ(property->GetHeadspaceVendor(), LWOOBJID_EMPTY);
}

TEST_F(HeadspaceVendorTests, AnOwnedHeadspaceGetsNone) {
	SetTemplateType(3);
	auto plaque = MakePlaque();
	auto* const property = plaque->GetComponent<PropertyManagementComponent>();
	property->SetOwnerId(OWNER);
	property->ShowHeadspaceVendor();
	EXPECT_EQ(property->GetHeadspaceVendor(), LWOOBJID_EMPTY);
}

// A property world's vendor is its zone script's to show
TEST_F(HeadspaceVendorTests, AnotherPropertyGetsNone) {
	SetTemplateType(0);
	auto plaque = MakePlaque();
	auto* const property = plaque->GetComponent<PropertyManagementComponent>();
	property->ShowHeadspaceVendor();
	EXPECT_EQ(property->GetHeadspaceVendor(), LWOOBJID_EMPTY);
}
