#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "FactionTriggerComponent.h"
#include "GameMessageHandler.h"
#include "GameMessages.h"
#include "InventoryComponent.h"
#include "eReplicaComponentType.h"

// The stat check of the destroyable (CheckTriggersAndFireIfNeeded) is owned by the faction trigger component, as the
// client's; the set triggers it runs are the inventory's
class FactionTriggerReceivedTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		info.lot = 1;
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	}
	void TearDown() override { TearDownDependencies(); }

	static bool Check(Entity& entity, const int32_t type) {
		GameMessages::CheckTriggersAndFireIfNeeded check;
		check.triggerType = type;
		check.param1 = 5;
		check.param2 = 0;
		check.param3 = 10;
		return entity.HandleMsg(check);
	}
};

TEST_F(FactionTriggerReceivedTests, TheComponentIsTheClientsType) {
	EXPECT_EQ(static_cast<uint32_t>(FactionTriggerComponent::ComponentType), 72u);
}

TEST_F(FactionTriggerReceivedTests, TheCheckReachesTheFactionTriggerComponent) {
	Entity player(0x1000000000000001LL, info);
	player.AddComponent<InventoryComponent>(-1);
	auto* const trigger = player.AddComponent<FactionTriggerComponent>(-1);
	trigger->Startup();

	using Trigger = GameMessages::CheckTriggersAndFireIfNeeded;
	for (const auto type : { Trigger::Health, Trigger::Armor, Trigger::Imagination }) EXPECT_TRUE(Check(player, type));
	// Any other check type is handled by doing nothing
	EXPECT_TRUE(Check(player, 99));
}

TEST_F(FactionTriggerReceivedTests, TheInventoryNoLongerHandlesTheCheck) {
	Entity player(0x1000000000000001LL, info);
	player.AddComponent<InventoryComponent>(-1);
	EXPECT_FALSE(Check(player, GameMessages::CheckTriggersAndFireIfNeeded::Armor));
}

TEST_F(FactionTriggerReceivedTests, TheCheckWithoutAnInventoryIsHandledAndDoesNothing) {
	Entity player(0x1000000000000001LL, info);
	player.AddComponent<FactionTriggerComponent>(-1)->Startup();
	EXPECT_TRUE(Check(player, GameMessages::CheckTriggersAndFireIfNeeded::Armor));
}

// A server-internal message: no client packet can name it
TEST_F(FactionTriggerReceivedTests, TheCheckIsNotAClientMessage) {
	EXPECT_EQ(GameMessageHandler::CreateReceived(MessageType::Game::CHECK_TRIGGERS_AND_FIRE_IF_NEEDED), nullptr);
}
