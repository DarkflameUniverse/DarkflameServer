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
#include "MissionComponent.h"
#include "Mission.h"
#include "MissionTask.h"
#include "CDMissionsTable.h"
#include "CDMissionTasksTable.h"
#include "CDClientManager.h"
#include "eMissionTaskType.h"
#include "eRacingTaskParam.h"
#include "GameDatabase/TestSQL/TestSQLDatabase.h"
#include "Zone.h"
#include "ZoneFile.h"
#include "Spawner.h"
#include "InventoryComponent.h"
#include "CDComponentsRegistryTable.h"
#include "CDObjectSkillsTable.h"
#include "CDItemComponentTable.h"
#include "eReplicaComponentType.h"
#include "CDActivitiesTable.h"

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

	static void SetStarted(RacingControlComponent& to, const bool started) {
		to.m_Started = started;
		if (started) to.m_StartTime = std::chrono::high_resolution_clock::now();
	}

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

// What a finish counts for: the racing tasks a finished race counts for (not lap times), and the race's score on the
// activity's leaderboard (time, gates as the laps, whether they won), for racers who finished only
class GateRushFinishTests : public GateRushGateTests {
protected:
	static constexpr uint32_t SAFE_MISSION = 9100;
	static constexpr uint32_t TIME_MISSION = 9101;
	static constexpr uint32_t COMPETE_MISSION = 9102;

	void SetUp() override {
		GateRushGateTests::SetUp();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		auto& missions = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		auto& tasks = CDClientManager::GetEntriesMutable<CDMissionTasksTable>();
		for (const auto& [id, param, value] : { std::tuple{ SAFE_MISSION, eRacingTaskParam::SAFE_DRIVER, 5 },
			std::tuple{ TIME_MISSION, eRacingTaskParam::TOTAL_TRACK_TIME, 600000 },
			std::tuple{ COMPETE_MISSION, eRacingTaskParam::COMPETED_IN_RACE, 5 } }) {
			CDMissions row{};
			row.id = id;
			row.isMission = true;
			row.cooldownTime = -1;
			missions.push_back(row);
			CDMissionTasks task{};
			task.id = id;
			task.taskType = static_cast<uint32_t>(eMissionTaskType::RACING);
			task.target = Game::zoneManager->GetZone()->GetWorldID(); // the test zone
			task.targetValue = value;
			task.taskParam1 = std::to_string(static_cast<int32_t>(param));
			tasks.push_back(task);
		}
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().clear();
		GateRushGateTests::TearDown();
	}

	// A race of `gates` gates (and two more) with two racers, both on the three racing missions
	void MissionRace(const int32_t gates) {
		Race(gates);
		for (const auto id : { RACER, OTHER }) {
			auto* const missions = Game::entityManager->GetEntity(id)->AddComponent<MissionComponent>(-1);
			for (const auto mission : { SAFE_MISSION, TIME_MISSION, COMPETE_MISSION }) missions->AcceptMission(mission, true);
		}
		for (int i = 0; i < gates + 2; i++) Gate(GATE + i); // some left for the other racer
	}

	static uint32_t Progress(const LWOOBJID player, const uint32_t mission) {
		auto* const component = Game::entityManager->GetEntity(player)->GetComponent<MissionComponent>();
		const auto* const found = component->GetMission(mission);
		return found ? found->GetTasks()[0]->GetProgress() : 0;
	}

	static const std::vector<TestSQLDatabase::RecordedScore>& Saved() { return static_cast<TestSQLDatabase*>(Database::Get())->m_SavedScores; }
};

TEST_F(GateRushFinishTests, FinishingCountsTheRacingTasks) {
	MissionRace(2);
	EXPECT_TRUE(Hit(CAR, GATE));
	// Mid-race: nothing yet
	EXPECT_EQ(Progress(RACER, SAFE_MISSION), 0u);
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	for (const auto id : { RACER, OTHER }) {
		EXPECT_EQ(Progress(id, SAFE_MISSION), 1u) << id; // finished without being smashed
		EXPECT_GE(Progress(id, TIME_MISSION), 1u) << id; // under the race time asked
		EXPECT_EQ(Progress(id, COMPETE_MISSION), 1u) << id;
	}
}

TEST_F(GateRushFinishTests, ASmashedRacerDoesNotCountSafeDriving) {
	MissionRace(2);
	race->GetPlayerData(OTHER)->smashedTimes = 1;
	EXPECT_TRUE(Hit(CAR, GATE));
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	EXPECT_EQ(Progress(RACER, SAFE_MISSION), 1u);
	EXPECT_EQ(Progress(OTHER, SAFE_MISSION), 0u);
	EXPECT_EQ(Progress(OTHER, COMPETE_MISSION), 1u);
}

TEST_F(GateRushFinishTests, TheLeaderboardGetsTheGatesCollected) {
	GameMessages::ConfigureRacingControl config;
	config.racingSettings.Insert<int32_t>(u"activityID", 57);
	raceEntity->HandleMsg(config);
	MissionRace(3);
	EXPECT_TRUE(Hit(OTHER_CAR, GATE));
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	EXPECT_TRUE(Hit(CAR, GATE + 2));
	EXPECT_TRUE(Saved().empty()); // not before the end
	EXPECT_TRUE(Hit(CAR, GATE + 3));

	// The winner's row, then the other racer's: the race time, the gates collected as the laps, won
	ASSERT_EQ(Saved().size(), 2u);
	EXPECT_EQ(Saved()[0].player, RACER);
	EXPECT_EQ(Saved()[0].activity, 57u);
	EXPECT_GE(Saved()[0].score.primaryScore, 0.0f);
	EXPECT_EQ(Saved()[0].score.secondaryScore, 3.0f);
	EXPECT_EQ(Saved()[0].score.tertiaryScore, 1.0f);
	EXPECT_EQ(Saved()[1].player, OTHER);
	EXPECT_EQ(Saved()[1].score.secondaryScore, 1.0f);
	EXPECT_EQ(Saved()[1].score.tertiaryScore, 0.0f);
}

// A racer who left is not ranked: no score, no tasks
TEST_F(GateRushFinishTests, ARacerWhoLeftGetsNothing) {
	MissionRace(2);
	EXPECT_TRUE(Hit(OTHER_CAR, GATE));
	race->OnRacerLeft(OTHER);
	EXPECT_TRUE(Hit(CAR, GATE + 1));
	EXPECT_TRUE(Hit(CAR, GATE + 2));
	ASSERT_EQ(Saved().size(), 1u);
	EXPECT_EQ(Saved()[0].player, RACER);
	EXPECT_EQ(Progress(RACER, COMPETE_MISSION), 1u);
	EXPECT_EQ(Progress(OTHER, COMPETE_MISSION), 0u);
	EXPECT_EQ(Progress(OTHER, SAFE_MISSION), 0u);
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

// A player loading into a race's world: let in with a car (and the race's cost, taken), sent back without one. The
// gate rush's activity (57) has no cost: its empty cost columns are read as -1
class GateRushLoadTests : public GateRushTests {
protected:
	static constexpr LOT CAR_LOT = 8092;
	static constexpr LOT TOKEN = 3039;
	static constexpr LWOOBJID PLAYER = 0x1000000000000002LL;
	std::unique_ptr<Entity> player;
	InventoryComponent* inventory{};

	void SetUp() override {
		GateRushTests::SetUp();
		RegisterItem(CAR_LOT, 22); // a vehicle: the models inventory
		RegisterItem(TOKEN, 14);
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		Game::entityManager->_addEntity(player.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player.reset();
		CDClientManager::GetEntriesMutable<CDActivitiesTable>().clear();
		GateRushTests::TearDown();
	}

	static void RegisterItem(const LOT lot, const int32_t itemType) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 999;
		component.itemType = itemType;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	// The race's activity row, with this cost
	void SetCost(const int32_t lot, const int32_t count) {
		auto& activities = CDClientManager::GetEntriesMutable<CDActivitiesTable>();
		activities.clear();
		CDActivities activity{};
		activity.ActivityID = 57;
		activity.optionalCostLOT = lot;
		activity.optionalCostCount = count;
		activities.push_back(activity);
		race->LoadActivityData(57);
	}

	void SetLoaded() { race->m_Loaded = true; }

	bool LetIn() const { return std::ranges::find(race->m_LobbyPlayers, PLAYER) != race->m_LobbyPlayers.end(); }
};

TEST_F(GateRushLoadTests, APlayerWithACarInTheirModelsIsLetIntoTheGateRush) {
	SetCost(-1, -1);
	inventory->AddItem(CAR_LOT, 1, eLootSourceType::NONE, eInventoryType::MODELS);
	ASSERT_NE(inventory->FindItemByLot(CAR_LOT), nullptr);
	race->OnPlayerLoaded(player.get());
	EXPECT_TRUE(LetIn());
}

TEST_F(GateRushLoadTests, APlayerWithoutACarIsNotLetIn) {
	SetCost(-1, -1);
	race->OnPlayerLoaded(player.get());
	EXPECT_FALSE(LetIn());
}

TEST_F(GateRushLoadTests, APlayerArrivingAfterTheStartIsNotLetIn) {
	SetCost(-1, -1);
	inventory->AddItem(CAR_LOT, 1, eLootSourceType::NONE, eInventoryType::MODELS);
	SetLoaded(); // the race has started
	race->OnPlayerLoaded(player.get());
	EXPECT_FALSE(LetIn());
}

// The other races cost one of their token, taken as the player loads
TEST_F(GateRushLoadTests, ARaceWithACostTakesIt) {
	SetCost(TOKEN, 1);
	inventory->AddItem(CAR_LOT, 1, eLootSourceType::NONE, eInventoryType::MODELS);
	inventory->AddItem(TOKEN, 2, eLootSourceType::NONE, eInventoryType::ITEMS);
	race->OnPlayerLoaded(player.get());
	EXPECT_TRUE(LetIn());
	EXPECT_EQ(inventory->GetLotCount(TOKEN), 1u);
}

TEST_F(GateRushLoadTests, ARaceWithACostTheyCannotPayDoesNotLetThemIn) {
	SetCost(TOKEN, 1);
	inventory->AddItem(CAR_LOT, 1, eLootSourceType::NONE, eInventoryType::MODELS);
	race->OnPlayerLoaded(player.get());
	EXPECT_FALSE(LetIn());
}

TEST_F(GateRushLoadTests, AnActivityWithoutACostTakesNothing) {
	SetCost(-1, -1);
	EXPECT_TRUE(race->TakeCost(player.get()));
	SetCost(0, 0);
	EXPECT_TRUE(race->TakeCost(player.get()));
}

// The gate rush maps' race path is the gates' spawner network (MainPath: the crystal gate, one at a time, 1 s respawn,
// activate on load off); the countdown activates it, and only it
class GateRushNetworkTests : public GateRushTests {
protected:
	void SetUp() override {
		GateRushTests::SetUp();
		// A spawner network is a spawner object, made from the CDClient (no components here)
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { 176, 13953, 14012, 14050 }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		// The weapon pickups' skills (cast type 6)
		auto& objectSkills = CDClientManager::GetEntriesMutable<CDObjectSkillsTable>();
		objectSkills.push_back({ 14012, 428, 6, 0 });
		objectSkills.push_back({ 14050, 412, 6, 0 });
	}

	void TearDown() override {
		std::erase_if(CDClientManager::GetEntriesMutable<CDObjectSkillsTable>(), [](const CDObjectSkills& entry) { return entry.castOnType == 6; });
		GateRushTests::TearDown();
	}

	Spawner* MakeNetwork(const std::string& name, const bool activeOnLoad, const LOT lot = 13953) {
		SpawnerInfo spawnerInfo{};
		spawnerInfo.name = name;
		spawnerInfo.templateID = lot;
		spawnerInfo.respawnTime = 1.0f;
		spawnerInfo.amountMaintained = 1;
		spawnerInfo.activeOnLoad = activeOnLoad;
		spawnerInfo.isNetwork = true;
		spawnerInfo.nodes.push_back(m_Nodes.emplace_back(std::make_unique<SpawnerNode>()).get());
		return Game::zoneManager->GetSpawner(Game::zoneManager->MakeSpawner(spawnerInfo));
	}

	std::vector<std::unique_ptr<SpawnerNode>> m_Nodes;
};

TEST_F(GateRushNetworkTests, TheGateNetworkIsNotActiveOnLoad) {
	auto* const gates = MakeNetwork("MainPath", false);
	ASSERT_NE(gates, nullptr);
	EXPECT_FALSE(gates->GetIsActive());
}

TEST_F(GateRushNetworkTests, TheCountdownActivatesTheRacePathsNetwork) {
	Configure(9);
	auto* const gates = MakeNetwork("MainPath", false);
	auto* const landmines = MakeNetwork("landmines", false);
	ASSERT_NE(gates, nullptr);
	ASSERT_NE(landmines, nullptr);
	race->OnCountdownStart();
	EXPECT_TRUE(gates->GetIsActive());
	EXPECT_FALSE(landmines->GetIsActive());
}

// The maps' "missiles" (TEST CAR POWERUP) and "landmines" (TEST CAR LANDMINE POWERUP) networks come out with the
// gates; a network of anything else stays as it is
TEST_F(GateRushNetworkTests, TheCountdownActivatesTheWeaponPickupNetworks) {
	Configure(9);
	auto* const gates = MakeNetwork("MainPath", false);
	auto* const missiles = MakeNetwork("missiles", false, 14012);
	auto* const landmines = MakeNetwork("landmines", false, 14050);
	auto* const other = MakeNetwork("Imagination", false, 176);
	ASSERT_NE(missiles, nullptr);
	ASSERT_NE(landmines, nullptr);
	race->OnCountdownStart();
	EXPECT_TRUE(gates->GetIsActive());
	EXPECT_TRUE(missiles->GetIsActive());
	EXPECT_TRUE(landmines->GetIsActive());
	EXPECT_FALSE(other->GetIsActive());
}

TEST_F(GateRushNetworkTests, ARestartedCountdownLeavesTheActiveNetworkAlone) {
	Configure(9);
	auto* const gates = MakeNetwork("MainPath", false);
	ASSERT_NE(gates, nullptr);
	race->OnCountdownStart();
	race->OnCountdownStart();
	EXPECT_TRUE(gates->GetIsActive());
}

TEST_F(GateRushNetworkTests, ARaceWithoutAGateNetworkActivatesNothing) {
	Configure(9, u"OtherPath");
	auto* const gates = MakeNetwork("MainPath", false);
	ASSERT_NE(gates, nullptr);
	race->OnCountdownStart();
	EXPECT_FALSE(gates->GetIsActive());
}
