#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "eMissionLockState.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "ObjectMessages.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Counts the reward choices it is told of
	class CountsResponses final : public CppScripts::Script {
	public:
		int told = 0;
		LWOOBJID lastPlayer = LWOOBJID_EMPTY;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&CountsResponses::OnRespondToMission>();
		}
		void OnRespondToMission(Entity* self, GameMessages::RespondToMissionEvent& event) {
			++told;
			lastPlayer = event.msg.playerID;
		}
	};
}

// The mission messages a client sends for its own player (RespondToMission, SetMissionTypeState, SetMissionViewed) are
// handled by the player's MissionComponent, and RequestUse by its CharacterComponent; each only when the player that
// sent it is the target.
class MissionReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID GIVER = 0x1000000000000020LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> giver;
	std::unique_ptr<Character> character;
	MissionComponent* missions{};
	CountsResponses script;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		entity = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		missions = entity->AddComponent<MissionComponent>(-1);
		entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		other->AddComponent<MissionComponent>(-1);
		info.lot = 0;
		giver = std::make_unique<Entity>(GIVER, info);
		giver->AddComponent<ScriptComponent>(-1)->SetScript(&script);
		Game::entityManager->_addEntity(entity.get());
		Game::entityManager->_addEntity(giver.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(GIVER);
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		giver.reset();
		character.reset();
		TearDownDependencies();
	}

	// Delivers a message to the player as a client at the player's address sending it as `sender` (nullptr: an
	// address with no player), the way Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity* const sender) {
		msg.target = PLAYER;
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return entity->HandleMsg(event);
	}
};

TEST_F(MissionReceivedTests, RespondToMissionTellsTheGiversScript) {
	GameMessages::RespondToMission msg;
	msg.missionID = 5;
	msg.playerID = PLAYER;
	msg.receiver = GIVER;
	msg.rewardItem = 1234;

	// Wrong sender: another player, or an address with no player
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_EQ(script.told, 0);
	// The player's own response, but naming another player
	auto naming = msg;
	naming.playerID = PLAYER + 1;
	EXPECT_FALSE(Deliver(naming, entity.get()));
	EXPECT_EQ(script.told, 0);

	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(script.told, 1);
	EXPECT_EQ(script.lastPlayer, PLAYER);

	// Delivered through the dispatcher's wrapper: a server-internal send is acted on
	GameMessages::Received<GameMessages::RespondToMission> received;
	static_cast<GameMessages::RespondToMission&>(received) = msg;
	received.target = PLAYER;
	received.Handle(*entity, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_EQ(script.told, 2);
}

TEST_F(MissionReceivedTests, SetMissionTypeStateIsOnlyRecordedForTheSender) {
	GameMessages::SetMissionTypeState msg;
	msg.type = "Location";
	msg.subtype = "Nimbus Station";
	msg.state = eMissionLockState::UNLOCKED;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_TRUE(missions->GetMissionTypeStates().empty());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(missions->GetMissionTypeStates().at("Location").at("Nimbus Station"), eMissionLockState::UNLOCKED);
}

TEST_F(MissionReceivedTests, SetMissionViewedIsOnlyHandledForTheSender) {
	GameMessages::SetMissionViewed msg;
	msg.missionID = 99;
	msg.viewed = true;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_TRUE(Deliver(msg, entity.get())); // no such mission in progress: left alone, as the client
}

TEST_F(MissionReceivedTests, RequestUseReachesTheUsedObjectOnlyForTheSender) {
	int used = 0;
	LWOOBJID user = LWOOBJID_EMPTY;
	giver->RegisterMsg(MessageType::Game::REQUEST_USE, [&](GameMessages::GameMsg& msg) {
		++used;
		user = static_cast<GameMessages::RequestUseEvent&>(msg).user->GetObjectID();
		return true;
		});

	GameMessages::RequestUse msg;
	msg.object = GIVER;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_EQ(used, 0);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(used, 1);
	EXPECT_EQ(user, PLAYER);

	// An object that does not exist is not an error
	msg.object = GIVER + 100;
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(used, 1);

	// The use the object receives is not a client's: the player does not use itself again
	GameMessages::RequestUse self;
	self.object = PLAYER;
	EXPECT_TRUE(Deliver(self, entity.get()));
}
