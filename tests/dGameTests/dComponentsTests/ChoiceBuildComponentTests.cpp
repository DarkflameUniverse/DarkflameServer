// The choice build: its ChoiceBuildComponent row and what a player using it does
#include "GameDependencies.h"

#include "BitStream.h"
#include "CDChoiceBuildComponentTable.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDRebuildComponentTable.h"
#include "Entity.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"

#include <gtest/gtest.h>
#include <vector>


namespace {
	constexpr LOT PICK_LOT = 7003;
	constexpr int32_t PICK_QUICKBUILD = 102;

	// The pick is made through the entity manager, which reads the CDClient: an empty one, with the pick's registry rows
	void ConnectChoiceCDClient() {
		if (!CDClientDatabase::isConnected) {
			CDClientDatabase::Connect(":memory:");
			for (const auto* table : {
				"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
				"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
				"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
				"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
				"ItemSets (setID INTEGER, itemIDs TEXT)",
				"Factions (faction INTEGER, enemyList TEXT)",
				}) {
				CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
			}
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(PICK_LOT), 0);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::QUICK_BUILD) << 32 | static_cast<uint64_t>(PICK_LOT), PICK_QUICKBUILD);
		auto& rebuilds = CDClientManager::GetEntriesMutable<CDRebuildComponentTable>();
		rebuilds.clear();
		CDRebuildComponent rebuild{};
		rebuild.id = PICK_QUICKBUILD;
		rebuild.reset_time = 60.0f;
		rebuild.complete_time = 0.0f;
		rebuild.take_imagination = 0;
		rebuild.time_before_smash = 10.0f;
		rebuilds.push_back(rebuild);
		auto& choiceBuilds = CDClientManager::GetEntriesMutable<CDChoiceBuildComponentTable>();
		choiceBuilds.clear();
		choiceBuilds.push_back(CDChoiceBuildComponent{ 4, { 7005, PICK_LOT, 7004 }, 2 });
	}
}


// The selections are LOTs split on ',' ';' or ':', in order; the stock rows write them with and without spaces
TEST(ChoiceBuildSelections, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("1;2:3"), (std::vector<LOT>{ 1, 2, 3 }));
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
}

class ChoiceBuildComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	// A quickbuild's construction: no destroyable (three empty bits), the builder block (nobody), then the state block
	// up to the choice build flag; then, for a pick, its reset time; then the activator position and reposition flag
	static void QuickBuildConstruction(RakNet::BitStream& expected, const bool isChoiceBuild, const float resetTime) {
		expected.Write(false);
		expected.Write(false);
		expected.Write(false);
		expected.Write(true);
		expected.Write<uint32_t>(0);
		expected.Write(true);
		expected.Write(eQuickBuildState::OPEN);
		expected.Write(false); // reset effect
		expected.Write(false); // activator
		expected.Write(0.0f);
		expected.Write(0.0f);
		expected.Write(isChoiceBuild);
		if (isChoiceBuild) expected.Write(resetTime);
		expected.Write(NiPoint3Constant::ZERO);
		expected.Write(true); // reposition the player
	}

	static std::vector<uint8_t> Bytes(RakNet::BitStream& stream) {
		return { stream.GetData(), stream.GetData() + stream.GetNumberOfBytesUsed() };
	}
};

// A pick (is_ChoiceBuild) carries its reset time right after the flag; any other quickbuild only the false flag
TEST_F(ChoiceBuildComponentTests, PickQuickBuildCarriesItsResetTime) {
	for (const bool isChoiceBuild : { false, true }) {
		Entity entity(0x0000400000000010LL, info);
		if (isChoiceBuild) entity.SetVar<bool>(u"is_ChoiceBuild", true);
		auto* const quickBuild = entity.AddComponent<QuickBuildComponent>(-1);
		quickBuild->SetResetTime(60.0f);
		// The pick reads its flag from the level config and spawns no activator (the plain one's would need the CDClient)
		if (isChoiceBuild) quickBuild->LoadConfigData();
		EXPECT_EQ(quickBuild->IsChoiceBuild(), isChoiceBuild);
		EXPECT_EQ(quickBuild->GetActivator(), nullptr);

		RakNet::BitStream stream;
		quickBuild->Serialize(stream, true);
		RakNet::BitStream expected;
		QuickBuildConstruction(expected, isChoiceBuild, 60.0f);
		EXPECT_EQ(stream.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
		EXPECT_EQ(Bytes(stream), Bytes(expected));
	}
}
