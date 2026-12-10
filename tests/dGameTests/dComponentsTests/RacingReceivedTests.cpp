#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "ModuleAssemblyComponent.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ReceivedMsg.h"
#include "ReplicaLiveBits.h"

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
		AddRacer(*race, RACER, CAR);
	}

	static void Start(RacingControlComponent& race) { race.m_Started = true; }

	static void AddRacer(RacingControlComponent& to, const LWOOBJID playerID, const LWOOBJID vehicleID) {
		RacingPlayerInfo racing{};
		racing.playerID = playerID;
		racing.vehicleID = vehicleID;
		to.m_RacingPlayers.push_back(racing);
		to.m_DirtyRacingPlayers = true;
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

// The cars of the other racers are loaded by every racer's client: they ask for their parts too
TEST_F(RacingReceivedTests, AssemblyQueryIsAnsweredForTheCarsOfTheRace) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	info.lot = 999;
	auto* const zoneControl = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	auto* const zoneRace = zoneControl->AddComponent<RacingControlComponent>(-1);
	AddRacer(*zoneRace, BYSTANDER, CAR);
	EXPECT_TRUE(zoneRace->IsRacingVehicle(CAR));
	EXPECT_FALSE(zoneRace->IsRacingVehicle(CAR + 1));

	Entity otherCar(CAR, info);
	otherCar.AddComponent<ModuleAssemblyComponent>(-1)->SetAssemblyPartsLOTs(u"8128");
	Entity strayCar(CAR + 1, info);
	strayCar.AddComponent<ModuleAssemblyComponent>(-1);
	const auto query = [&](Entity& car) {
		GameMessages::ModuleAssemblyQueryData msg;
		msg.target = car.GetObjectID();
		GameMessages::NetGameMsgEvent<GameMessages::ModuleAssemblyQueryData> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = racer.get();
		return car.HandleMsg(event);
	};
	EXPECT_TRUE(query(otherCar));
	EXPECT_FALSE(query(strayCar));
}

// Live (GruntMonkey, Velocity Lane orbs, idx 1361; LOT 9306): the race's construction. The players (none yet), the
// players loading count, no loading players, no ranks, the laps (3) and path (MainPath), no results. Live's count was
// the 6 it expected; here it is the players so far (0).
TEST_F(RacingReceivedTests, ConstructionBlocksAreLive) {
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	auto live = ReplicaLiveBits::FromHex("8000000041800818004002680308034803700280030803a0034000", 214);
	live.replace(34, 16, std::string(16, '0'));
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh, true), live);
}

// Live (same capture, idx 8471, the whole update 27b2c90900): after the race's start, an update with nothing else
// changed has only the post-race ranks and the results, both empty; before the start neither
TEST_F(RacingReceivedTests, UpdateAfterTheStartIsLive) {
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh), "000000");
	Start(*fresh);
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh), "00010010");
}

// Live (same capture, idx 1547): a racer added while loading: the players with their values and the loading players
// (not loaded), no ranks or results yet
TEST_F(RacingReceivedTests, RacerLoadingUpdateHasPlayersAndLoading) {
	RakNet::BitStream first;
	race->Serialize(first, false);
	const auto bits = ReplicaLiveBits::Of(first);
	EXPECT_EQ(bits[0], '1'); // the players
	EXPECT_EQ(ReplicaLiveBits::Serialized(*race).substr(0, 2), "00"); // written once
}
