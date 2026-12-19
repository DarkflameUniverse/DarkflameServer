#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "CDChoiceBuildComponentTable.h"
#include "Entity.h"
#include "GameMessages.h"
#include "QuickBuildComponent.h"

#include <memory>
#include <vector>

namespace {
	std::vector<uint8_t> Bytes(const RakNet::BitStream& stream) {
		return { stream.GetData(), stream.GetData() + stream.GetNumberOfBytesUsed() };
	}
}

class ChoiceBuildQuickBuildTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// A quickbuild a choice build spawned has no activator, and its construction carries the reset time after the flag
TEST_F(ChoiceBuildQuickBuildTest, PickCarriesItsResetTime) {
	auto pickInfo = info;
	pickInfo.settings.Insert<bool>(u"is_ChoiceBuild", true);
	auto entity = std::make_unique<Entity>(0x0000400000000010LL, pickInfo);
	auto* const quickBuild = entity->AddComponent<QuickBuildComponent>(-1);
	ASSERT_NE(quickBuild, nullptr);
	quickBuild->SetResetTime(60.0f);
	EXPECT_TRUE(quickBuild->IsChoiceBuild());
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);

	RakNet::BitStream stream;
	quickBuild->Serialize(stream, true);

	RakNet::BitStream expected;
	// No destroyable: three empty bits, then the scripted activity block with nobody building
	expected.Write(false);
	expected.Write(false);
	expected.Write(false);
	expected.Write(true);
	expected.Write<uint32_t>(0);
	// The state block
	expected.Write(true);
	expected.Write(eQuickBuildState::OPEN);
	expected.Write(false); // reset effect
	expected.Write(false); // activator
	expected.Write(0.0f);
	expected.Write(0.0f);
	expected.Write(true); // is choice build
	expected.Write(60.0f); // reset time
	expected.Write(quickBuild->GetActivatorPosition());
	expected.Write(true); // reposition the player

	EXPECT_EQ(stream.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(Bytes(stream), Bytes(expected));
}

// The stock rows write the selections with and without spaces after the commas
TEST(ChoiceBuildSelectionsTest, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
}

TEST(ChoiceBuildSelectionsTest, SkipsWhatDoesNotParse) {
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections(" , ,").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("\t7003 ,7004\t"), (std::vector<LOT>{ 7003, 7004 }));
}
