// The vendor's replica block: one flag, then the two "has items" bits when it is set. A construction always carries them;
// an update only after a change, and a construction leaves a change pending for the players already watching.
#include "GameDependencies.h"

#include "VendorComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"

#include <gtest/gtest.h>

class VendorReplicaTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		// the vendor's stock tables, with no rows
		for (const auto* const table : { "LootMatrix", "LootTable", "VendorComponent" }) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + " (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER);");
		}
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	}
	void TearDown() override { TearDownDependencies(); }

	static std::vector<bool> Bits(BaseVendorComponent& vendor, const bool construction) {
		RakNet::BitStream stream;
		vendor.Serialize(stream, construction);
		std::vector<bool> bits;
		const auto total = stream.GetNumberOfBitsUsed();
		for (uint32_t i = 0; i < total; i++) {
			bool bit{};
			stream.Read(bit);
			bits.push_back(bit);
		}
		return bits;
	}
};

TEST_F(VendorReplicaTests, ConstructionCarriesBothBits) {
	Entity entity(90, info);
	auto* const vendor = entity.AddComponent<VendorComponent>(-1);
	EXPECT_EQ(Bits(*vendor, true), (std::vector<bool>{ true, false, false }));
	vendor->SetHasStandardCostItems(true);
	vendor->SetHasMultiCostItems(true);
	EXPECT_EQ(Bits(*vendor, true), (std::vector<bool>{ true, true, true }));
}

TEST_F(VendorReplicaTests, UpdateWithoutAChangeIsOneBit) {
	Entity entity(91, info);
	auto* const vendor = entity.AddComponent<VendorComponent>(-1);
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ false }));
}

TEST_F(VendorReplicaTests, ChangeIsWrittenOnceInAnUpdate) {
	Entity entity(92, info);
	auto* const vendor = entity.AddComponent<VendorComponent>(-1);
	vendor->SetHasMultiCostItems(true);
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ true, false, true }));
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ false }));
}

TEST_F(VendorReplicaTests, SettingTheSameValueIsNoChange) {
	Entity entity(93, info);
	auto* const vendor = entity.AddComponent<VendorComponent>(-1);
	vendor->SetHasStandardCostItems(false);
	vendor->SetHasMultiCostItems(false);
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ false }));
	vendor->SetHasStandardCostItems(true);
	Bits(*vendor, false);
	vendor->SetHasStandardCostItems(true);
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ false }));
}

// A construction goes to one client: the change waiting for the others is still written in the next update
TEST_F(VendorReplicaTests, ConstructionLeavesAChangePending) {
	Entity entity(94, info);
	auto* const vendor = entity.AddComponent<VendorComponent>(-1);
	vendor->SetHasStandardCostItems(true);
	Bits(*vendor, true);
	EXPECT_EQ(Bits(*vendor, false), (std::vector<bool>{ true, true, false }));
}
