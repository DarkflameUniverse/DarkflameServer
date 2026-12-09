#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BuildBorderComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "ModularBuildComponent.h"
#include "EntityManager.h"
#include "BuildingMessages.h"
#include "GameMessages.h"
#include "PropertyManagementComponent.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The messages a client sends while building. Those addressed to the property's plaque act only for a player that may
// build on the property; those addressed to a build border only for a player that used it; the rest only for the player
// that sent them.
class BuildingReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID OWNER = 0x1000000000000001LL;
	static constexpr LWOOBJID VISITOR = 0x1000000000000002LL;
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;

	std::unique_ptr<Entity> owner;
	std::unique_ptr<Entity> visitor;
	std::unique_ptr<Entity> plaque;
	PropertyManagementComponent* property{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		info.lot = 1; // a player
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		owner = std::make_unique<Entity>(OWNER, info);
		owner->AddComponent<InventoryComponent>(-1);
		visitor = std::make_unique<Entity>(VISITOR, info);
		visitor->AddComponent<InventoryComponent>(-1);
		info.lot = 3315;
		plaque = std::make_unique<Entity>(PLAQUE, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		property->SetOwnerId(OWNER);
	}

	void TearDown() override {
		plaque.reset();
		owner.reset();
		visitor.reset();
		TearDownDependencies();
	}

	// Delivers a message to `target` as a client sending it as `sender` (nullptr: an address with no player), the way
	// Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	size_t Sent() { return static_cast<dServerMock*>(Game::server)->GetSentPackets().size(); }
	void ClearSent() { static_cast<dServerMock*>(Game::server)->ClearSentPackets(); }
};

// The plaque answers a start of building with the same item, to the player that sent it and may build here
TEST_F(BuildingReceivedTests, TheThinkingHatStartsBuildingOnlyForABuilder) {
	GameMessages::StartBuildingWithItem start;
	start.sourceLot = 6086;
	ClearSent();

	EXPECT_FALSE(Deliver(start, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(start, *plaque, nullptr));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(property->IsArranging(*visitor));

	EXPECT_TRUE(Deliver(start, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	EXPECT_TRUE(property->IsArranging(*owner));

	// an object that is not a plaque has no one to answer
	EXPECT_FALSE(Deliver(start, *owner, owner.get()));
}

// Picking something new to arrange starts arranging again only for a player the plaque answered before and that may
// still build; leaving ends it for anyone, and no one but the player that sent it is heard
TEST_F(BuildingReceivedTests, ArrangingAtThePlaqueGoesOnOnlyForAnArranger) {
	GameMessages::DoneArrangingWithItem pick;
	pick.newSourceType = 4;
	GameMessages::DoneArrangingWithItem leave;
	leave.newSourceType = 0;
	ClearSent();

	// never started: handled (the items go back), nothing sent
	EXPECT_TRUE(Deliver(pick, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(Deliver(pick, *plaque, nullptr));

	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 1u);

	// a visitor who is not arranging is not answered, and cannot end the owner's arranging
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *plaque, visitor.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_TRUE(Deliver(leave, *plaque, visitor.get()));
	EXPECT_TRUE(property->IsArranging(*owner));

	EXPECT_TRUE(Deliver(leave, *plaque, owner.get()));
	EXPECT_FALSE(property->IsArranging(*owner));
	EXPECT_EQ(Sent(), 0u);
}

class BuildBorderTests : public BuildingReceivedTests {
protected:
	static constexpr LWOOBJID BORDER = 0x0000400000000009LL;
	std::unique_ptr<Entity> border;
	BuildBorderComponent* borderComponent{};

	void SetUp() override {
		BuildingReceivedTests::SetUp();
		info.lot = 9980;
		border = std::make_unique<Entity>(BORDER, info);
		borderComponent = border->AddComponent<BuildBorderComponent>(-1);
		border->AddComponent<ModularBuildComponent>(-1);
	}

	void TearDown() override {
		border.reset();
		BuildingReceivedTests::TearDown();
	}
};

TEST_F(BuildBorderTests, ArrangingAtTheBorderGoesOnOnlyForAPlayerWhoUsedIt) {
	GameMessages::DoneArrangingWithItem pick;
	pick.newSourceType = 4;
	GameMessages::DoneArrangingWithItem leave;
	leave.newSourceType = 0;
	ClearSent();

	EXPECT_TRUE(Deliver(pick, *border, owner.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(Deliver(pick, *border, nullptr));

	borderComponent->AddUser(*owner);
	EXPECT_TRUE(Deliver(pick, *border, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *border, visitor.get()));
	EXPECT_EQ(Sent(), 0u);

	EXPECT_TRUE(Deliver(leave, *border, owner.get()));
	EXPECT_FALSE(borderComponent->HasUser(*owner));
}

// A finished modular build is taken from a player who used the border, for that player only
TEST_F(BuildBorderTests, AModularBuildIsFinishedOnlyByAPlayerWhoUsedTheBorder) {
	GameMessages::ModularBuildFinish finish;
	finish.modules = { 1, 2, 3 };
	ClearSent();

	EXPECT_FALSE(Deliver(finish, *border, owner.get()));
	EXPECT_EQ(Sent(), 0u);

	borderComponent->AddUser(*owner);
	EXPECT_FALSE(Deliver(finish, *border, visitor.get()));
	EXPECT_FALSE(Deliver(finish, *border, nullptr));
	EXPECT_FALSE(Deliver(finish, *plaque, owner.get())); // not a border
	EXPECT_EQ(Sent(), 0u);

	// the parts are not in the player's inventory: they are taken out of the build
	EXPECT_TRUE(Deliver(finish, *border, owner.get()));
	EXPECT_EQ(Sent(), 2u);
}
