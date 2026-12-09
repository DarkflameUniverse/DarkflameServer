#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "PropertyEditorComponent.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The messages a client sends about the property it stands on. Those it addresses to its player are taken by the
// player's property editor, which acts only for the player that sent them and only when that player may build here;
// those it addresses to the plaque are taken by the property.
class PropertyReceivedTests : public GameDependenciesTest {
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
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER);");
		info.lot = 1; // a player
		owner = std::make_unique<Entity>(OWNER, info);
		owner->AddComponent<PropertyEditorComponent>(-1);
		visitor = std::make_unique<Entity>(VISITOR, info);
		visitor->AddComponent<PropertyEditorComponent>(-1);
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
};

TEST_F(PropertyReceivedTests, TheOwnerStartsAndStopsEditing) {
	EXPECT_TRUE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_EQ(property->GetBuilderCount(), 1u);
	EXPECT_TRUE(Deliver(GameMessages::PropertyEditorEnd{}, *owner, owner.get()));
	EXPECT_EQ(property->GetBuilderCount(), 0u);
}

// A player who may not build here, another player's message to the owner and an address with no player do nothing
TEST_F(PropertyReceivedTests, EditorBeginAndEndNeedTheSendingPlayerToBeAbleToBuild) {
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, nullptr));
	EXPECT_EQ(property->GetBuilderCount(), 0u);

	ASSERT_TRUE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorEnd{}, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorEnd{}, *visitor, visitor.get()));
	EXPECT_EQ(property->GetBuilderCount(), 1u);
}

TEST_F(PropertyReceivedTests, TheEditorWantsAPropertyInTheWorld) {
	plaque.reset(); // the property is gone: nothing to edit
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, owner.get()));
}

TEST_F(PropertyReceivedTests, TheEditorGetsTheModelsOnThePropertyOnlyForTheBuilder) {
	property->AddModel(0x1000000000000100LL, 0x0000400000000100LL);
	auto* const server = static_cast<dServerMock*>(Game::server);
	server->ClearSentPackets();

	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, visitor.get()));
	EXPECT_TRUE(server->GetSentPackets().empty());

	EXPECT_TRUE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, owner.get()));
	EXPECT_EQ(server->GetSentPackets().size(), 1u);
}
