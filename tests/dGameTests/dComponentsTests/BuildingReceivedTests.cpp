#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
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
		info.lot = 1; // a player
		owner = std::make_unique<Entity>(OWNER, info);
		visitor = std::make_unique<Entity>(VISITOR, info);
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
