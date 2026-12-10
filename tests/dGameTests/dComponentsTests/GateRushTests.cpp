#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GateRushComponent.h"
#include "ScriptMessages.h"
#include "CppScripts.h"
#include "CDClientDatabase.h"
#include "ai/RACING/GATE_RUSH/GateRushGateServer.h"
#include "SimplePhysicsComponent.h"
#include "ObjectMessages.h"
#include "RacingMessages.h"
#include "MovementMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "ReplicaLiveBits.h"
#include "dZoneManager.h"
#include "Zone.h"
#include "ZoneFile.h"

#include <algorithm>
#include <thread>

// The gate rush's construction and updates, read the way the client reads them (the racing base, then the gate
// rush's block)
class GateRushTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID RACE = 70368744177662;
	static constexpr LWOOBJID RACER = 0x1000000000000001LL;
	static constexpr LWOOBJID CAR = 0x1000000000000040LL;

	std::unique_ptr<Entity> raceEntity;
	GateRushComponent* race{};

	void SetUp() override {
		SetUpDependencies();
		info.lot = 14588;
		raceEntity = std::make_unique<Entity>(RACE, info);
		race = raceEntity->AddComponent<GateRushComponent>(57);
		Game::entityManager->_addEntity(raceEntity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(RACE);
		raceEntity.reset();
		TearDownDependencies();
	}

	void Configure(const int32_t gates, const std::u16string& path = u"MainPath") {
		GameMessages::ConfigureRacingControl config;
		config.racingSettings.Insert<int32_t>(u"Number_of_Gates", gates);
		config.racingSettings.Insert<std::u16string>(u"Race_PathName", path);
		raceEntity->HandleMsg(config);
	}

	static void SetStarted(RacingControlComponent& to, const bool started) { to.m_Started = started; }

	static void AddRacer(RacingControlComponent& to, const LWOOBJID playerID, const LWOOBJID vehicleID) {
		RacingPlayerInfo racing{};
		racing.playerID = playerID;
		racing.vehicleID = vehicleID;
		to.m_RacingPlayers.push_back(racing);
		to.m_DirtyRacingPlayers = true;
	}

	// What the client's gate rush reads from a serialization
	struct Read {
		bool players{};
		uint32_t playerCount{};
		bool loadingCount{};
		uint16_t playersLoading{};
		bool loading{};
		bool ranks{};
		bool gateRush{};
		uint16_t gates{};
		std::u16string path;
	};

	static Read ReadAsClient(RakNet::BitStream& stream) {
		Read read;
		// The activity's players (each: player, ten floats)
		EXPECT_TRUE(stream.Read(read.players));
		if (read.players) {
			EXPECT_TRUE(stream.Read(read.playerCount));
			for (uint32_t i = 0; i < read.playerCount; i++) {
				LWOOBJID player{};
				EXPECT_TRUE(stream.Read(player));
				for (int value = 0; value < 10; value++) {
					float f{};
					EXPECT_TRUE(stream.Read(f));
				}
			}
		}
		// The racing base: players loading, the loading players, the post-race ranks
		EXPECT_TRUE(stream.Read(read.loadingCount));
		if (read.loadingCount) EXPECT_TRUE(stream.Read(read.playersLoading));
		EXPECT_TRUE(stream.Read(read.loading));
		if (read.loading) {
			bool more{};
			while (stream.Read(more) && more) {
				LWOOBJID player{}, car{};
				uint32_t position{};
				bool ready{};
				EXPECT_TRUE(stream.Read(player));
				EXPECT_TRUE(stream.Read(car));
				EXPECT_TRUE(stream.Read(position));
				EXPECT_TRUE(stream.Read(ready));
			}
		}
		EXPECT_TRUE(stream.Read(read.ranks));
		if (read.ranks) {
			bool more{};
			while (stream.Read(more) && more) {
				LWOOBJID player{};
				uint32_t rank{};
				EXPECT_TRUE(stream.Read(player));
				EXPECT_TRUE(stream.Read(rank));
			}
		}
		// The gate rush: the gates, then the path
		EXPECT_TRUE(stream.Read(read.gateRush));
		if (read.gateRush) {
			EXPECT_TRUE(stream.Read(read.gates));
			uint16_t length{};
			EXPECT_TRUE(stream.Read(length));
			for (uint16_t i = 0; i < length; i++) {
				char16_t character{};
				EXPECT_TRUE(stream.Read(character));
				read.path += character;
			}
		}
		return read;
	}

	Read Serialize(const bool initial) {
		RakNet::BitStream stream;
		race->Serialize(stream, initial);
		auto read = ReadAsClient(stream);
		EXPECT_EQ(stream.GetReadOffset(), stream.GetNumberOfBitsUsed()); // nothing after the gate rush's block
		return read;
	}
};

TEST_F(GateRushTests, ConstructionHasTheGatesAndThePath) {
	Configure(9);
	const auto read = Serialize(true);
	EXPECT_TRUE(read.players);
	EXPECT_EQ(read.playerCount, 0u);
	EXPECT_TRUE(read.loadingCount);
	EXPECT_FALSE(read.loading);
	EXPECT_FALSE(read.ranks);
	EXPECT_TRUE(read.gateRush);
	EXPECT_EQ(read.gates, 9);
	EXPECT_EQ(read.path, u"MainPath");
}

TEST_F(GateRushTests, ConstructionBitsAreTheClientLayout) {
	Configure(2, u"P");
	RakNet::BitStream stream;
	race->Serialize(stream, true);
	// players (1, u32 0), loading count (1, u16 0), no loading, no ranks, gate rush (1, u16 2, u16 1, 'P')
	const std::string expected = std::string("1") + std::string(32, '0') + "1" + std::string(16, '0') + "0" + "0" + "1"
		+ "0000001000000000" + "0000000100000000" + "0101000000000000";
	EXPECT_EQ(ReplicaLiveBits::Of(stream), expected);
}

TEST_F(GateRushTests, BeforeConfiguringThereAreNoGates) {
	EXPECT_EQ(Serialize(true).gates, 0);
}

TEST_F(GateRushTests, UpdatesHaveNoGateRushBlock) {
	Configure(9);
	Serialize(true);
	AddRacer(*race, RACER, CAR);
	const auto read = Serialize(false);
	EXPECT_TRUE(read.players);
	EXPECT_EQ(read.playerCount, 1u);
	EXPECT_TRUE(read.loading);
	EXPECT_FALSE(read.gateRush);
}

// After the racing control in the client's component order
TEST_F(GateRushTests, WrittenInTheObjectsComponents) {
	Configure(9);
	RakNet::BitStream stream;
	raceEntity->WriteComponents(stream, eReplicaPacketType::CONSTRUCTION);
	auto read = ReadAsClient(stream);
	EXPECT_EQ(read.gates, 9);
	EXPECT_EQ(stream.GetReadOffset(), stream.GetNumberOfBitsUsed());
}

// Whatever asks for the race of the zone (a player loading, a car smashed, a pickup, a car's assembly) finds the gate
// rush: the client's gate rush answers as a racing control
TEST_F(GateRushTests, TheGateRushIsTheZonesRace) {
	EXPECT_EQ(RacingControlComponent::Of(raceEntity.get()), race);
	const auto races = RacingControlComponent::All();
	EXPECT_NE(std::ranges::find(races, race), races.end());

	Entity other(RACE + 1, info);
	auto* const racing = other.AddComponent<RacingControlComponent>(-1);
	EXPECT_EQ(RacingControlComponent::Of(&other), racing);

	Entity none(RACE + 2, info);
	EXPECT_EQ(RacingControlComponent::Of(&none), nullptr);
	EXPECT_EQ(RacingControlComponent::Of(nullptr), nullptr);
}

// The gates: a gate's script tells the race of it (AddGate, RemoveGate) and every client hears of it; a racer's car
// hitting a live gate collects it for them and every client hears of it; the first racer to the race's count ends the
// race, ranked by gates
class GateRushGateTests : public GateRushTests {
protected:
	static constexpr LWOOBJID OTHER = 0x1000000000000002LL;
	static constexpr LWOOBJID OTHER_CAR = 0x1000000000000041LL;
	static constexpr LWOOBJID GATE = 0x1000000000000100LL;

	std::vector<std::unique_ptr<Entity>> entities;

	Entity* Make(const LWOOBJID id, const LOT lot, const NiPoint3& position = NiPoint3Constant::ZERO) {
		info.lot = lot;
		info.pos = position;
		entities.push_back(std::make_unique<Entity>(id, info));
		entities.back()->AddComponent<SimplePhysicsComponent>(-1)->SetPosition(position);
		Game::entityManager->_addEntity(entities.back().get());
		return entities.back().get();
	}

	void TearDown() override {
		for (const auto& entity : entities) Game::entityManager->_removeEntity(entity->GetObjectID());
		entities.clear();
		GateRushTests::TearDown();
	}

	dServerMock& Mock() { return *static_cast<dServerMock*>(Game::server); }

	void Notify(Entity& gate, const std::u16string& name) {
		GameMessages::NotifyObject notify(RACE, gate.GetObjectID(), name);
		GameMessages::NetGameMsgEvent<GameMessages::NotifyObject> event(notify);
		event.sender = &gate;
		raceEntity->HandleMsg(event);
	}

	bool Hit(const LWOOBJID vehicle, const LWOOBJID gate, Entity* const sender = nullptr, const bool fromClient = false) {
		GameMessages::GateRushVehicleHitGate hit;
		hit.target = RACE;
		hit.vehicleID = vehicle;
		hit.objHit = gate;
		GameMessages::NetGameMsgEvent<GameMessages::GateRushVehicleHitGate> event(hit);
		if (fromClient) event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = sender;
		return raceEntity->HandleMsg(event);
	}

	// Two racers with their cars, a running race of `gates` gates
	void Race(const int32_t gates) {
		Configure(gates);
		Make(RACER, 1);
		Make(OTHER, 1);
		Make(CAR, 8092);
		Make(OTHER_CAR, 8092);
		AddRacer(*race, RACER, CAR);
		AddRacer(*race, OTHER, OTHER_CAR);
		SetStarted(*race, true);
	}

	Entity* Gate(const LWOOBJID id, const NiPoint3& position = NiPoint3(1.0f, 2.0f, 3.0f)) {
		auto* const gate = Make(id, 9941, position);
		Notify(*gate, u"AddGate");
		return gate;
	}
};

TEST_F(GateRushGateTests, AGateTellsEveryClientWhereItIs) {
	Mock().ClearSentPackets();
	Gate(GATE, NiPoint3(1.0f, 2.0f, 3.0f));
	const auto added = GameMessageTestUtils::SentGameMessages<GameMessages::GateRushAddGate>(Mock().GetSentPackets());
	ASSERT_EQ(added.size(), 1u);
	EXPECT_EQ(added[0].target, RACE);
	EXPECT_EQ(added[0].objectID, GATE);
	EXPECT_EQ(added[0].pos, NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_TRUE(Mock().GetSentPackets()[0].broadcast);
	EXPECT_EQ(race->GetGates().count(GATE), 1u);

	Notify(*Game::entityManager->GetEntity(GATE), u"RemoveGate");
	const auto removed = GameMessageTestUtils::SentGameMessages<GameMessages::GateRushRemoveGate>(Mock().GetSentPackets());
	ASSERT_EQ(removed.size(), 1u);
	EXPECT_EQ(removed[0].objectID, GATE);
	EXPECT_TRUE(race->GetGates().empty());
}

// A client can't add a gate
TEST_F(GateRushGateTests, OnlyAGateOnTheServerIsAGate) {
	auto* const gate = Make(GATE, 9941);
	GameMessages::NotifyObject notify(RACE, GATE, u"AddGate");
	GameMessages::NetGameMsgEvent<GameMessages::NotifyObject> event(notify);
	event.sysAddr = GameMessageTestUtils::ClientAddress();
	event.sender = gate;
	EXPECT_FALSE(raceEntity->HandleMsg(event));
	EXPECT_TRUE(race->GetGates().empty());
}

TEST_F(GateRushGateTests, AHitGateIsTheRacersOnce) {
	Race(9);
	Gate(GATE);
	Mock().ClearSentPackets();
	EXPECT_TRUE(Hit(CAR, GATE));
	EXPECT_EQ(race->GetGatesCollected(RACER), 1u);
	const auto collected = GameMessageTestUtils::SentGameMessages<GameMessages::GateRushPlayerCollectedGate>(Mock().GetSentPackets());
	ASSERT_EQ(collected.size(), 1u);
	EXPECT_EQ(collected[0].target, RACE);
	EXPECT_EQ(collected[0].playerID, RACER);

	// The other racer's car, a moment later: the gate is gone
	EXPECT_FALSE(Hit(OTHER_CAR, GATE));
	EXPECT_EQ(race->GetGatesCollected(OTHER), 0u);
}

TEST_F(GateRushGateTests, NotAGateOrNotARacersCarCollectsNothing) {
	Race(9);
	Gate(GATE);
	EXPECT_FALSE(Hit(CAR, GATE + 1));
	EXPECT_FALSE(Hit(CAR + 5, GATE));
	EXPECT_EQ(race->GetGatesCollected(RACER), 0u);
	EXPECT_EQ(race->GetGates().count(GATE), 1u);
}

// A client tells of its own car only
TEST_F(GateRushGateTests, AClientCantHitForAnotherRacersCar) {
	Race(9);
	Gate(GATE);
	EXPECT_FALSE(Hit(CAR, GATE, Game::entityManager->GetEntity(OTHER), true));
	EXPECT_EQ(race->GetGatesCollected(RACER), 0u);
}

TEST_F(GateRushGateTests, BeforeTheStartGatesAreNotCollected) {
	Race(9);
	SetStarted(*race, false);
	Gate(GATE);
	EXPECT_FALSE(Hit(CAR, GATE));
}

// The first to the count ends the race for everyone: ranks by gates, each racer told they finished
TEST_F(GateRushGateTests, TheFirstToTheCountEndsTheRace) {
	Race(2);
	Gate(GATE);
	Gate(GATE + 1);
	Gate(GATE + 2);
	EXPECT_TRUE(Hit(OTHER_CAR, GATE));
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	EXPECT_EQ(race->GetPlayerData(RACER)->finished, 0u);
	Mock().ClearSentPackets();
	EXPECT_TRUE(Hit(OTHER_CAR, GATE + 2));
	EXPECT_EQ(race->GetPlayerData(OTHER)->finished, 1u);
	EXPECT_EQ(race->GetPlayerData(RACER)->finished, 2u);
	const auto finished = GameMessageTestUtils::SentGameMessages<GameMessages::NotifyRacingClient>(Mock().GetSentPackets());
	EXPECT_EQ(finished.size(), 8u); // four leaderboard notices each, as a racing control's finish

	// The post-race ranks: the winner first
	RakNet::BitStream stream;
	race->Serialize(stream, false);
	const auto read = ReadAsClient(stream);
	EXPECT_TRUE(read.ranks);

	// Over: nothing more is collected
	Gate(GATE + 3);
	EXPECT_FALSE(Hit(CAR, GATE + 3));
}

// Racers with as many gates as each other: whoever reached that count first ranks ahead, whichever the racer order
TEST_F(GateRushGateTests, EqualGatesRankTheFirstToGetThereAhead) {
	constexpr LWOOBJID THIRD = 0x1000000000000003LL;
	constexpr LWOOBJID THIRD_CAR = 0x1000000000000042LL;
	Race(3);
	Make(THIRD, 1);
	Make(THIRD_CAR, 8092);
	AddRacer(*race, THIRD, THIRD_CAR);
	for (int i = 0; i < 6; i++) Gate(GATE + i);
	const auto pause = [] { std::this_thread::sleep_for(std::chrono::milliseconds(3)); };

	// The third racer's gate first, then the first racer's: the third is ahead although it is later in the racers
	EXPECT_TRUE(Hit(THIRD_CAR, GATE));
	pause();
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	pause();
	EXPECT_TRUE(Hit(OTHER_CAR, GATE + 2));
	EXPECT_EQ(race->GetPlayerData(OTHER)->finished, 0u);
	EXPECT_EQ(race->GetGatesCollected(OTHER), 1u);
	EXPECT_EQ(race->GetGatesCollected(THIRD), 1u);
	EXPECT_EQ(race->GetGatesCollected(RACER), 1u);
	// The other racer gets to the count: the winner, then the two with a gate each in the order they got it
	EXPECT_TRUE(Hit(OTHER_CAR, GATE + 4));
	pause();
	EXPECT_TRUE(Hit(OTHER_CAR, GATE + 5));
	EXPECT_EQ(race->GetPlayerData(OTHER)->finished, 1u);
	EXPECT_EQ(race->GetPlayerData(THIRD)->finished, 2u);
	EXPECT_EQ(race->GetPlayerData(RACER)->finished, 3u);
}

// A player loading in hears of the gates already there
TEST_F(GateRushGateTests, ALoadingPlayerHearsOfTheGates) {
	Gate(GATE);
	Gate(GATE + 1);
	Mock().ClearSentPackets();
	auto* const player = Make(RACER, 1);
	race->OnPlayerLoaded(player);
	EXPECT_EQ(GameMessageTestUtils::SentGameMessages<GameMessages::GateRushAddGate>(Mock().GetSentPackets()).size(), 2u);
}

// The gate rush test zones' scripts are ported: the zone control (the race's configuration), the gates and the
// activators (as the racing activators)
TEST_F(GateRushTests, TheGateRushScriptsArePorted) {
	for (const auto* const name : {
		"scripts\\TestAndExample\\test_shane\\GATERUSH_Control_Server.lua",
		"scripts\\TestAndExample\\test_shane\\GATERUSH_FANCY_Control_Server.lua",
		"scripts\\TestAndExample\\test_shane\\GATERUSH_Gate_Volume_Server.lua",
		"scripts\\TestAndExample\\test_shane\\GATERUSH_Activator_Server.lua",
		"scripts\\TestAndExample\\test_shane\\GATERUSH_FANCY_Activator_Server.lua" }) {
		EXPECT_TRUE(CppScripts::IsPorted(name)) << name;
		EXPECT_NE(CppScripts::GetScript(raceEntity.get(), name), CppScripts::GetInvalidScript()) << name;
	}
}

// The zone control's script configures the race: 9 gates on MainPath
TEST_F(GateRushTests, TheZoneScriptConfiguresNineGates) {
	CppScripts::GetScript(raceEntity.get(), "scripts\\TestAndExample\\test_shane\\GATERUSH_FANCY_Control_Server.lua")->OnStartup(raceEntity.get());
	const auto read = Serialize(true);
	EXPECT_EQ(read.gates, 9);
	EXPECT_EQ(read.path, u"MainPath");
}

// A gate tells the zone's race when it spawns and when it dies
TEST_F(GateRushGateTests, AGatesScriptTellsTheZonesRace) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	info.lot = 14588;
	auto* const zone = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	ASSERT_EQ(Game::entityManager->GetZoneControlEntity(), zone);
	auto* const zoneRace = zone->AddComponent<GateRushComponent>(57);
	auto* const gate = Make(GATE, 9941, NiPoint3(4.0f, 5.0f, 6.0f));
	auto* const script = CppScripts::GetScript(gate, "scripts\\TestAndExample\\test_shane\\GATERUSH_Gate_Volume_Server.lua");
	script->OnStartup(gate);
	ASSERT_EQ(zoneRace->GetGates().count(GATE), 1u);
	EXPECT_EQ(zoneRace->GetGates().at(GATE), NiPoint3(4.0f, 5.0f, 6.0f));
	GameMessages::DieEvent die;
	static_cast<GateRushGateServer*>(script)->OnDie(gate, die);
	EXPECT_TRUE(zoneRace->GetGates().empty());
}

// A smashed car comes back at the last reset point of the path its racer passed (the client's gate rush ignores the
// racing reset message, so the car is teleported); before any point it is the start marker
class GateRushRespawnTests : public GateRushGateTests {
protected:
	static constexpr NiPoint3 START{ 5.0f, 6.0f, 7.0f };

	void SetUp() override {
		GateRushGateTests::SetUp();
		// A track along +Z, reset points every 100 units
		Path path;
		path.pathName = "MainPath";
		for (int i = 0; i < 4; i++) {
			auto& waypoint = path.pathWaypoints.emplace_back();
			waypoint.position = NiPoint3(0.0f, 0.0f, 100.0f * static_cast<float>(i));
			waypoint.racing.isResetNode = true;
		}
		path.waypointCount = 4;
		const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);
		Race(9);
		auto* const racer = race->GetPlayerData(RACER);
		racer->respawnPosition = START;
		racer->respawnRotation = QuatUtils::IDENTITY;
	}

	void Drive(const NiPoint3& to) {
		Game::entityManager->GetEntity(CAR)->SetPosition(to);
		race->RunRace(0.1f);
	}

	// The teleports of the car sent so far
	std::vector<GameMessages::Teleport> CarTeleports() {
		auto found = GameMessageTestUtils::SentGameMessages<GameMessages::Teleport>(Mock().GetSentPackets());
		std::erase_if(found, [](const GameMessages::Teleport& teleport) { return teleport.target != CAR; });
		return found;
	}

	// The racer's car smashed and its two seconds up
	void Smash() {
		race->OnRequestDie(Game::entityManager->GetEntity(RACER));
		auto* const car = Game::entityManager->GetEntity(CAR);
		car->Update(0.0f); // the timer is taken up
		car->Update(2.5f);
	}
};

TEST_F(GateRushRespawnTests, DrivingThePathMovesTheResetPoint) {
	EXPECT_EQ(race->GetPlayerData(RACER)->respawnPosition, START);
	Drive(NiPoint3(0.0f, 0.0f, 205.0f));
	EXPECT_EQ(race->GetPlayerData(RACER)->respawnIndex, 2u);
	EXPECT_EQ(race->GetPlayerData(RACER)->respawnPosition, NiPoint3(0.0f, 5.0f, 200.0f));
	// Driving on past the last point is not a lap: the start is not a reset point again
	Drive(NiPoint3(0.0f, 0.0f, 300.0f));
	EXPECT_EQ(race->GetPlayerData(RACER)->respawnIndex, 3u);
	Drive(NiPoint3(0.0f, 0.0f, 0.0f));
	EXPECT_EQ(race->GetPlayerData(RACER)->lap, 0u);
	EXPECT_EQ(race->GetPlayerData(RACER)->finished, 0u);
}

TEST_F(GateRushRespawnTests, ASmashedCarComesBackAtTheLastResetPointItPassed) {
	Drive(NiPoint3(0.0f, 0.0f, 105.0f));
	Drive(NiPoint3(30.0f, 0.0f, 150.0f)); // past point 1, not yet at 2
	Mock().ClearSentPackets();
	Smash();
	auto* const car = Game::entityManager->GetEntity(CAR);
	EXPECT_EQ(car->GetPosition(), NiPoint3(0.0f, 5.0f, 100.0f));
	const auto teleports = CarTeleports();
	ASSERT_EQ(teleports.size(), 1u);
	EXPECT_EQ(teleports[0].pos, NiPoint3(0.0f, 5.0f, 100.0f));
	EXPECT_TRUE(teleports[0].bSetRotation);
}

TEST_F(GateRushRespawnTests, BeforePassingAnyPointTheCarComesBackAtItsStart) {
	Game::entityManager->GetEntity(CAR)->SetPosition(NiPoint3(500.0f, 0.0f, 500.0f));
	Mock().ClearSentPackets();
	Smash();
	EXPECT_EQ(Game::entityManager->GetEntity(CAR)->GetPosition(), START);
	const auto teleports = CarTeleports();
	ASSERT_EQ(teleports.size(), 1u);
	EXPECT_EQ(teleports[0].pos, START);
}
