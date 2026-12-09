#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ShootingGalleryComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Records what it is told of an activity
	class ActivityProbe final : public CppScripts::Script {
	public:
		int stateChanges = 0;
		std::u16string lastChange;
		std::vector<std::string>* order{};
		const char* name = "";
		int shots = 0;
		int exits = 0;
		LWOOBJID lastExit = LWOOBJID_EMPTY;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&ActivityProbe::OnActivityStateChangeRequest>();
			registrar.Register<&ActivityProbe::OnShootingGalleryFire>();
			registrar.Register<&ActivityProbe::OnRequestActivityExit>();
		}
		void OnActivityStateChangeRequest(Entity* self, GameMessages::ActivityStateChangeRequestEvent& event) {
			++stateChanges;
			lastChange = event.msg.stringValue;
			if (order) order->push_back(name);
		}
		void OnShootingGalleryFire(Entity& self, GameMessages::ShootingGalleryFireEvent& fire) { ++shots; }
		void OnRequestActivityExit(Entity* self, GameMessages::RequestActivityExitEvent& event) {
			++exits;
			lastExit = event.msg.userID;
		}
	};
}

// What the client's player asks of the activities (MatchRequest, the leaderboard summary, ActivityStateChangeRequest)
// is handled by its CharacterComponent, and a cancelled RequestActivityExit by the script of the activity; each only
// for the player that sent it.
class ActivityReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID ACTIVITY = 0x1000000000000030LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> activity;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	ActivityProbe script;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		info.lot = 1;
		entity = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), ClientAddress());
		info.lot = 0;
		activity = std::make_unique<Entity>(ACTIVITY, info);
		activity->AddComponent<ScriptComponent>(-1)->SetScript(&script);
		Game::entityManager->_addEntity(entity.get());
		Game::entityManager->_addEntity(other.get());
		Game::entityManager->_addEntity(activity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(ACTIVITY);
		Game::entityManager->_removeEntity(PLAYER + 1);
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		activity.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	// Delivers a message to `to` as a client sending it as `sender` (nullptr: an address with no player), the way
	// Received does
	template<typename Msg>
	bool Deliver(Entity& to, Msg msg, Entity* const sender) {
		msg.target = to.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return to.HandleMsg(event);
	}
};

TEST_F(ActivityReceivedTests, MatchRequestIsOnlyHandledForTheSender) {
	GameMessages::MatchRequest msg;
	msg.type = 0;
	msg.value = 0; // no activity to join
	EXPECT_FALSE(Deliver(*entity, msg, other.get()));
	EXPECT_FALSE(Deliver(*entity, msg, nullptr));
	EXPECT_TRUE(Deliver(*entity, msg, entity.get()));
}

TEST_F(ActivityReceivedTests, LeaderboardSummaryIsOnlyHandledForTheSender) {
	GameMessages::RequestActivitySummaryLeaderboardData msg;
	// Sent to another player, or to an object, it is not answered
	EXPECT_FALSE(Deliver(*entity, msg, other.get()));
	EXPECT_FALSE(Deliver(*entity, msg, nullptr));
	EXPECT_FALSE(Deliver(*activity, msg, entity.get()));
}

TEST_F(ActivityReceivedTests, ActivityStateChangeTellsTheGalleriesScripts) {
	ActivityProbe galleryScript;
	auto gallery = std::make_unique<Entity>(ACTIVITY + 1, info);
	gallery->AddComponent<ShootingGalleryComponent>(-1);
	gallery->AddComponent<ScriptComponent>(-1)->SetScript(&galleryScript);
	Game::entityManager->_addEntity(gallery.get());

	GameMessages::ActivityStateChangeRequest msg;
	msg.stringValue = u"exit";
	EXPECT_FALSE(Deliver(*entity, msg, other.get()));
	EXPECT_FALSE(Deliver(*entity, msg, nullptr));
	// Sent to an object it is not handled either: only a player's own request is
	EXPECT_FALSE(Deliver(*activity, msg, entity.get()));
	EXPECT_EQ(galleryScript.stateChanges, 0);

	EXPECT_TRUE(Deliver(*entity, msg, entity.get()));
	EXPECT_EQ(galleryScript.stateChanges, 1);
	EXPECT_EQ(galleryScript.lastChange, u"exit");
	Game::entityManager->_removeEntity(ACTIVITY + 1);
}

TEST_F(ActivityReceivedTests, ActivityExitIsOnlyHandledForTheSender) {
	GameMessages::RequestActivityExit msg;
	msg.bUserCancel = true;
	msg.userID = PLAYER;

	EXPECT_FALSE(Deliver(*activity, msg, other.get()));
	EXPECT_FALSE(Deliver(*activity, msg, nullptr));
	// The sender naming another player
	auto naming = msg;
	naming.userID = PLAYER + 1;
	EXPECT_FALSE(Deliver(*activity, naming, entity.get()));
	// An exit that is not a cancel is not acted on
	auto notCancel = msg;
	notCancel.bUserCancel = false;
	EXPECT_FALSE(Deliver(*activity, notCancel, entity.get()));
	EXPECT_EQ(script.exits, 0);

	EXPECT_TRUE(Deliver(*activity, msg, entity.get()));
	EXPECT_EQ(script.exits, 1);
	EXPECT_EQ(script.lastExit, PLAYER);

	// Through the dispatcher's wrapper: a server-internal send names any player
	GameMessages::Received<GameMessages::RequestActivityExit> received;
	received.bUserCancel = true;
	received.userID = PLAYER + 1;
	received.target = ACTIVITY;
	received.Handle(*activity, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_EQ(script.exits, 2);
}

// The cannon of a shooting gallery takes the aim and the shots of the player in it only.
TEST_F(ActivityReceivedTests, TheCannonOnlyTakesThePlayerInIt) {
	ActivityProbe cannonScript;
	auto cannon = std::make_unique<Entity>(ACTIVITY + 2, info);
	auto* const gallery = cannon->AddComponent<ShootingGalleryComponent>(-1);
	cannon->AddComponent<ScriptComponent>(-1)->SetScript(&cannonScript);
	Game::entityManager->_addEntity(cannon.get());

	GameMessages::UpdateShootingGalleryRotation aim;
	aim.angle = 1.5f;
	GameMessages::ShootingGalleryFire fire;

	// Nobody in the cannon yet
	EXPECT_FALSE(Deliver(*cannon, aim, entity.get()));
	EXPECT_FALSE(Deliver(*cannon, fire, entity.get()));
	gallery->SetCurrentPlayerID(PLAYER);

	// Another player, or an address with no player
	EXPECT_FALSE(Deliver(*cannon, aim, other.get()));
	EXPECT_FALSE(Deliver(*cannon, aim, nullptr));
	EXPECT_FALSE(Deliver(*cannon, fire, other.get()));
	EXPECT_FALSE(Deliver(*cannon, fire, nullptr));
	EXPECT_NE(gallery->GetDynamicParams().cannonAngle, 1.5f);
	EXPECT_EQ(cannonScript.shots, 0);

	EXPECT_TRUE(Deliver(*cannon, aim, entity.get()));
	EXPECT_EQ(gallery->GetDynamicParams().cannonAngle, 1.5f);
	EXPECT_TRUE(Deliver(*cannon, fire, entity.get()));
	EXPECT_EQ(cannonScript.shots, 1);

	// Through the dispatcher's wrapper (a server-internal send)
	GameMessages::Received<GameMessages::ShootingGalleryFire> received;
	received.target = cannon->GetObjectID();
	received.Handle(*cannon, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_EQ(cannonScript.shots, 2);
	Game::entityManager->_removeEntity(ACTIVITY + 2);
}


// The galleries' scripts hear of a state change first, then the player's own script (its script component, after its
// character component); a gallery addressed directly by a client does not hear of it, a server send to it does
TEST_F(ActivityReceivedTests, ActivityStateChangeReachesTheGalleriesThenThePlayersScript) {
	std::vector<std::string> order;
	ActivityProbe galleryScript;
	galleryScript.order = &order;
	galleryScript.name = "gallery";
	ActivityProbe playerScript;
	playerScript.order = &order;
	playerScript.name = "player";
	auto gallery = std::make_unique<Entity>(ACTIVITY + 1, info);
	gallery->AddComponent<ShootingGalleryComponent>(-1);
	gallery->AddComponent<ScriptComponent>(-1)->SetScript(&galleryScript);
	Game::entityManager->_addEntity(gallery.get());
	entity->AddComponent<ScriptComponent>(-1)->SetScript(&playerScript);

	GameMessages::ActivityStateChangeRequest msg;
	msg.stringValue = u"start";
	EXPECT_FALSE(Deliver(*gallery, msg, entity.get()));
	EXPECT_TRUE(order.empty());
	EXPECT_FALSE(Deliver(*entity, msg, other.get()));
	EXPECT_TRUE(order.empty());

	EXPECT_TRUE(Deliver(*entity, msg, entity.get()));
	EXPECT_EQ(order, (std::vector<std::string>{ "gallery", "player" }));
	EXPECT_EQ(playerScript.lastChange, u"start");

	GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest> internal(msg);
	EXPECT_TRUE(gallery->HandleMsg(internal));
	EXPECT_EQ(galleryScript.stateChanges, 2);
	Game::entityManager->_removeEntity(ACTIVITY + 1);
}
