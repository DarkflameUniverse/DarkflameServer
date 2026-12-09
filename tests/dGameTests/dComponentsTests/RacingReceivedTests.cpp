#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// What a racer's client tells the race (the zone's control object): it is the racer that sent it
class RacingReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID RACE = 70368744177662;
	static constexpr LWOOBJID RACER = 0x1000000000000001LL;
	static constexpr LWOOBJID BYSTANDER = 0x1000000000000002LL;
	static constexpr LWOOBJID CAR = 0x1000000000000040LL;

	std::unique_ptr<Entity> raceEntity;
	std::unique_ptr<Entity> racer;
	std::unique_ptr<Entity> bystander;
	RacingControlComponent* race{};

	void SetUp() override {
		SetUpDependencies();
		info.lot = 9306;
		raceEntity = std::make_unique<Entity>(RACE, info);
		race = raceEntity->AddComponent<RacingControlComponent>(-1);
		info.lot = 1;
		racer = std::make_unique<Entity>(RACER, info);
		bystander = std::make_unique<Entity>(BYSTANDER, info);
		Game::entityManager->_addEntity(raceEntity.get());
		Game::entityManager->_addEntity(racer.get());
		Game::entityManager->_addEntity(bystander.get());
		RacingPlayerInfo racing{};
		racing.playerID = RACER;
		racing.vehicleID = CAR;
		race->m_RacingPlayers.push_back(racing);
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(BYSTANDER);
		Game::entityManager->_removeEntity(RACER);
		Game::entityManager->_removeEntity(RACE);
		bystander.reset();
		racer.reset();
		raceEntity.reset();
		TearDownDependencies();
	}

	template<typename Msg>
	bool Deliver(const LWOOBJID playerID, Entity* const sender, const bool fromClient = true) {
		Msg msg;
		msg.target = RACE;
		msg.playerID = playerID;
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		if (fromClient) event.sysAddr = ClientAddress();
		event.sender = sender;
		return raceEntity->HandleMsg(event);
	}

	size_t Loaded() {
		return SentGameMessages<GameMessages::RacingPlayerLoaded>(static_cast<dServerMock*>(Game::server)->GetSentPackets()).size();
	}
};

TEST_F(RacingReceivedTests, ClientReadyIsForTheRacerThatSentIt) {
	// Another player's client, an address with no player, a player that is not racing: nothing happens
	EXPECT_FALSE(Deliver<GameMessages::RacingClientReady>(RACER, bystander.get()));
	EXPECT_FALSE(Deliver<GameMessages::RacingClientReady>(RACER, nullptr));
	EXPECT_FALSE(Deliver<GameMessages::RacingClientReady>(BYSTANDER, bystander.get()));
	EXPECT_FALSE(race->GetPlayerData(RACER)->playerLoaded);
	EXPECT_EQ(Loaded(), 0u);

	EXPECT_TRUE(Deliver<GameMessages::RacingClientReady>(RACER, racer.get()));
	EXPECT_TRUE(race->GetPlayerData(RACER)->playerLoaded);
	EXPECT_EQ(Loaded(), 1u);
}

TEST_F(RacingReceivedTests, PlayerInfoResetFinishedIsForTheRacerThatSentIt) {
	EXPECT_FALSE(Deliver<GameMessages::RacingPlayerInfoResetFinished>(RACER, bystander.get()));
	EXPECT_FALSE(Deliver<GameMessages::RacingPlayerInfoResetFinished>(RACER, nullptr));
	EXPECT_FALSE(Deliver<GameMessages::RacingPlayerInfoResetFinished>(BYSTANDER, bystander.get()));
	EXPECT_TRUE(Deliver<GameMessages::RacingPlayerInfoResetFinished>(RACER, racer.get()));
}

// A server-internal send names the player and is not checked against a sender
TEST_F(RacingReceivedTests, ServerInternalSendsAreNotChecked) {
	EXPECT_TRUE(Deliver<GameMessages::RacingClientReady>(RACER, nullptr, false));
	EXPECT_TRUE(race->GetPlayerData(RACER)->playerLoaded);
}

// Other objects do not take it
TEST_F(RacingReceivedTests, OnlyTheRaceHandlesIt) {
	GameMessages::RacingClientReady msg;
	msg.target = RACER;
	msg.playerID = RACER;
	GameMessages::NetGameMsgEvent<GameMessages::RacingClientReady> event(msg);
	event.sysAddr = ClientAddress();
	event.sender = racer.get();
	EXPECT_FALSE(racer->HandleMsg(event));
}
