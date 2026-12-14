#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CombatMessages.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "ModuleAssemblyComponent.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ScriptMessages.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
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
	static void AllReady(RacingControlComponent& race) { race.m_AllPlayersReady = true; }

	// A racer finishing (place, race time and best lap in milliseconds), as the race's run marks it
	static void Finish(RacingControlComponent& race, const LWOOBJID playerID, const uint32_t place, const int64_t raceMs, const int64_t bestLapMs) {
		auto* const racer = race.GetPlayerData(playerID);
		racer->finished = place;
		racer->raceTime = std::chrono::milliseconds(raceMs);
		racer->bestLapTime = std::chrono::milliseconds(bestLapMs);
		race.m_Finished = place;
		race.m_FinishedPlayersPending = true; // as the race's run marks a finish
	}

	// The whole live packet (hex) as bits, and what the entity writes for it as bits
	static std::string HexBits(const std::string& hex) { return ReplicaLiveBits::FromHex(hex, static_cast<uint32_t>(hex.size() * 4)); }

	// A float as the bits a stream writes for it
	static std::string FloatBits(const float value) {
		RakNet::BitStream stream;
		stream.Write(value);
		return ReplicaLiveBits::Of(stream);
	}

	// Live's race times were not whole milliseconds (DLU keeps them in milliseconds): each live time in the live bits
	// becomes what DLU writes for the nearest millisecond
	static void ReplaceTime(std::string& bits, const float live, const int64_t ms) {
		const auto from = FloatBits(live);
		const auto to = FloatBits(ms / 1000.0f);
		size_t found = 0;
		for (auto at = bits.find(from); at != std::string::npos; at = bits.find(from, at + 32)) {
			bits.replace(at, 32, to);
			found++;
		}
		EXPECT_GT(found, 0u);
	}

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
// players loading count (the 6 racers of the match), no loading players, no ranks, the laps (3) and path (MainPath),
// no results. The count comes from the instance's launch (the match's players, as ZoneLoadedInfo's maxPlayersSoft).
TEST_F(RacingReceivedTests, ConstructionBlocksAreLive) {
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	GameMessages::ZoneLoadedInfo loaded;
	loaded.maxPlayersSoft = 6;
	other.HandleMsg(loaded);
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh, true), ReplicaLiveBits::FromHex("8000000041800818004002680308034803700280030803a0034000", 214));
}

// Live (same capture, idx 1547, 1891, 2197): racers added while loading: the players and the loading players, never
// the count again (live wrote it in the construction only)
TEST_F(RacingReceivedTests, TheExpectedCountIsNotWrittenAgain) {
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	GameMessages::ZoneLoadedInfo loaded;
	loaded.maxPlayersSoft = 6;
	other.HandleMsg(loaded);
	ReplicaLiveBits::Serialized(*fresh, true);
	for (LWOOBJID i = 0; i < 6; i++) {
		AddRacer(*fresh, RACER + i, CAR + i);
		const auto bits = ReplicaLiveBits::Serialized(*fresh);
		const size_t countFlag = 1 + 32 + (i + 1) * (64 + 10 * 32); // after the players block
		EXPECT_EQ(bits.substr(0, 1), "1");
		EXPECT_EQ(bits.substr(countFlag, 2), "01"); // no count, the loading players
	}
}

// A race not started for a match (no launch count) writes the players so far, again when that grows
TEST_F(RacingReceivedTests, WithoutALaunchCountTheCountFollowsTheRacers) {
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	auto construction = ReplicaLiveBits::Serialized(*fresh, true);
	EXPECT_EQ(construction.substr(33, 17), "1" + std::string(16, '0'));
	AddRacer(*fresh, RACER, CAR);
	const auto bits = ReplicaLiveBits::Serialized(*fresh);
	EXPECT_EQ(bits.substr(1 + 32 + 64 + 10 * 32, 17), "1" "0000000100000000"); // the count, 1 (little endian)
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

// Live (GruntMonkey, talk to Velocity Lane, idx 13845; network ID 46542): the winner left (NotifyRacingClient EXIT, then
// REMOVE_PLAYER and their car and character gone) and the next update had the players block without them; the ranks
// and the results still had them. The racing control blocks of that update (the packet's children changed too).
TEST_F(RacingReceivedTests, ARacerWhoLeftIsRemovedFromThePlayers) {
	constexpr LWOOBJID WINNER = 1152921507172426977;
	constexpr LWOOBJID DRIVING = 1152921507817115447;
	constexpr LWOOBJID SECOND = 1152921510436607007;
	Entity other(RACE + 1, info);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	AddRacer(*fresh, WINNER, CAR);
	AddRacer(*fresh, DRIVING, CAR + 1);
	AddRacer(*fresh, SECOND, CAR + 2);
	AllReady(*fresh);
	Start(*fresh);
	Finish(*fresh, WINNER, 1, 191068, 62914);
	Finish(*fresh, SECOND, 2, 191631, 60404);
	ReplicaLiveBits::Serialized(*fresh);

	Entity winner(WINNER, info);
	GameMessages::PlayerExit exit;
	exit.player = &winner;
	other.HandleMsg(exit);
	ASSERT_TRUE(fresh->GetPlayerData(WINNER)->left);

	auto live = ReplicaLiveBits::FromHex(
		"810000001be7ac5f80000008000000000000000000000000000000000000000000000000000000000000000000000000000000000f8a3dad8"
		"08000080000000040509fa1804f38a1000000000000000000000000000000000000000000000000000000001f0d275cc000000080080000"
		"047c51ed6c0400004008000000f8693ae600000004002a1ed0a0044fd0e3e28f6b602000020013ce28501427e860", 1260);
	ReplaceTime(live, 191.068359375f, 191068);
	ReplaceTime(live, 62.9140625f, 62914);
	ReplaceTime(live, 191.630859375f, 191631);
	ReplaceTime(live, 60.404296875f, 60404);
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh), live);
	// Leaving again (their character going after the exit button) changes nothing
	other.HandleMsg(exit);
	EXPECT_EQ(ReplicaLiveBits::Serialized(*fresh).substr(0, 1), "0");
}

// Velocity Lane orbs: the six racers of the race (network ID 51634), set up as live had them when one finished
#define VELOCITY_ORBS_RACERS { 1152921507439867292, 1152921508468326976, 1152921510069476995, 1152921510183472436, \
	1152921510423021536, 1152921510436607007 }

// Live (GruntMonkey, Velocity Lane orbs, the whole updates idx 20217 and 20234): the first racer of six finished. The
// update with the new rank and the results came first (idx 20217, no players block); the players block with the
// finisher's race time, best lap and won came 17 ms later (idx 20234). Aaron's choice: every finish goes this way.
TEST_F(RacingReceivedTests, AFinishIsTheRanksThenThePlayersAsLive) {
	constexpr LWOOBJID RACERS[] = VELOCITY_ORBS_RACERS;
	info.lot = 9306;
	Entity other(RACE + 1, info);
	other.AddComponent<ScriptComponent>(-1, "", false);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	for (uint32_t i = 0; i < 6; i++) AddRacer(*fresh, RACERS[i], CAR + i);
	AllReady(*fresh);
	Start(*fresh);
	ReplicaLiveBits::SerializationHex(other, 51634);

	Finish(*fresh, RACERS[5], 1, 195719, 63961);
	auto ranks = HexBits(
		"27b2c90c7c51ed6c0400004004000000c7c51ed6c040000400361fd0802e10d0c0");
	ReplaceTime(ranks, 195.71875f, 195719);
	ReplaceTime(ranks, 63.9609375f, 63961);
	EXPECT_EQ(HexBits(ReplicaLiveBits::SerializationHex(other, 51634)), ranks);

	auto players = HexBits(
		"27b2c941800000271d772a000000040000000000000000000000000000000000000000000000000000000000000000000000000000000010"
		"208a79800000040000000000000000000000000000000000000000000000000000000000000000000000000000000020c7a6514040000400"
		"0000000000000000000000000000000000000000000000000000000000000000000000000000000d23591300400004000000000000000000"
		"000000000000000000000000000000000000000000000000000000000000003831ead6804000040000000000000000000000000000000000"
		"000000000000000000000000000000000000000000000007c51ed6c040000400000000002e10d0c0361fd08000200fc00000000000000000"
		"0000000000000000000000000000000c7c51ed6c0400004004000000c7c51ed6c040000400361fd0802e10d0c0");
	ReplaceTime(players, 195.71875f, 195719);
	ReplaceTime(players, 63.9609375f, 63961);
	EXPECT_EQ(HexBits(ReplicaLiveBits::SerializationHex(other, 51634)), players);
	// and then neither again: the ranks and results only
	EXPECT_EQ(HexBits(ReplicaLiveBits::SerializationHex(other, 51634)), ranks);
}

// Live (same capture, idx 20588, the whole update): the second finisher's players block (with the winner's). Live wrote
// it in the same update as the new rank and results for this finish (6 of the 7 captured finishes); following Aaron's
// choice the ranks and results go one update before it, and this update is the one after.
TEST_F(RacingReceivedTests, TheSecondFinishersPlayersAreLive) {
	constexpr LWOOBJID RACERS[] = VELOCITY_ORBS_RACERS;
	info.lot = 9306;
	Entity other(RACE + 1, info);
	other.AddComponent<ScriptComponent>(-1, "", false);
	auto* const fresh = other.AddComponent<RacingControlComponent>(-1);
	for (uint32_t i = 0; i < 6; i++) AddRacer(*fresh, RACERS[i], CAR + i);
	AllReady(*fresh);
	Start(*fresh);
	Finish(*fresh, RACERS[5], 1, 195719, 63961);
	ReplicaLiveBits::SerializationHex(other, 51634);
	ReplicaLiveBits::SerializationHex(other, 51634);

	Finish(*fresh, RACERS[2], 2, 198947, 63117);
	const auto ranksFirst = HexBits(ReplicaLiveBits::SerializationHex(other, 51634));
	EXPECT_EQ(ranksFirst.substr(24, 2), "00"); // no children, no players block
	auto live = HexBits(
		"27b2c941800000271d772a000000040000000000000000000000000000000000000000000000000000000000000000000000000000000010"
		"208a79800000040000000000000000000000000000000000000000000000000000000000000000000000000000000020c7a6514040000400"
		"000000203c9190c01e1f10800000000000000000000000000000000000000000000000000000000d23591300400004000000000000000000"
		"000000000000000000000000000000000000000000000000000000000000003831ead6804000040000000000000000000000000000000000"
		"000000000000000000000000000000000000000000000007c51ed6c040000400000000002e10d0c0361fd08000200fc00000000000000000"
		"0000000000000000000000000000000e0c7a651404000040080000023e28f6b602000020020000007063d328a0200002000f0f88501e48c8"
		"71f147b5b0100001000d87f4200b843430");
	ReplaceTime(live, 195.71875f, 195719);
	ReplaceTime(live, 63.9609375f, 63961);
	ReplaceTime(live, 198.947265625f, 198947);
	ReplaceTime(live, 63.1171875f, 63117);
	EXPECT_EQ(HexBits(ReplicaLiveBits::SerializationHex(other, 51634)), live);
}

// A smashed car keeps its driver, as live: Die goes to the car only, the racer stays possessing it (no possession
// change and no Die for the racer), and the car comes back with Resurrect two seconds later (live race captures: 22
// car smashes, each Die to the car then Resurrect to it, no possession message in between)
TEST_F(RacingReceivedTests, ASmashedCarKeepsItsDriver) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	info.lot = 8092;
	Entity car(CAR, info);
	auto* const possessable = car.AddComponent<PossessableComponent>(-1);
	car.AddComponent<DestroyableComponent>(-1)->SetMaxImagination(60.0f);
	Game::entityManager->_addEntity(&car);
	auto* const possessor = racer->AddComponent<PossessorComponent>(-1);
	auto* const racerDestroyable = racer->AddComponent<DestroyableComponent>(-1);
	racerDestroyable->SetMaxHealth(4.0f);
	racerDestroyable->SetHealth(4);
	possessable->SetPossessor(RACER);
	possessor->SetPossessable(CAR);

	const auto smashed = Capture([&] { race->OnRequestDie(racer.get()); });
	const auto dies = SentGameMessages<GameMessages::Die>(smashed);
	ASSERT_EQ(dies.size(), 1u);
	EXPECT_EQ(dies[0].target, CAR);
	EXPECT_EQ(possessor->GetPossessable(), CAR);
	EXPECT_EQ(possessable->GetPossessor(), RACER);
	EXPECT_FALSE(possessor->GetIsDismounting());
	EXPECT_FALSE(racerDestroyable->GetIsDead());

	car.Update(0.0f); // the respawn timer starts with the next update
	const auto back = Capture([&] { car.Update(2.5f); });
	const auto resurrects = SentGameMessages<GameMessages::Resurrect>(back);
	ASSERT_EQ(resurrects.size(), 1u);
	EXPECT_EQ(resurrects[0].target, CAR);
	EXPECT_TRUE(SentGameMessages<GameMessages::Die>(back).empty());
	EXPECT_EQ(possessor->GetPossessable(), CAR);
	EXPECT_EQ(possessable->GetPossessor(), RACER);
	Game::entityManager->_removeEntity(CAR);
}

// A racer's car brought to no health (a missile's hit) is wrecked by the race, not smashed for good: Die to the car, it
// stays alive on the server and comes back with Resurrect. A car of no racer is not the race's to wreck.
TEST_F(RacingReceivedTests, ACarBroughtDownIsWreckedByTheRace) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	Game::zoneManager->_setZoneControlObject(raceEntity.get());
	info.lot = 8092;
	Entity car(CAR, info);
	car.AddComponent<PossessableComponent>(-1)->SetPossessor(RACER);
	auto* const destroyable = car.AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(1.0f);
	destroyable->SetHealth(1);
	Game::entityManager->_addEntity(&car);

	const auto hit = Capture([&] { destroyable->Damage(1, CAR + 7, 429); });
	const auto dies = SentGameMessages<GameMessages::Die>(hit);
	ASSERT_EQ(dies.size(), 1u);
	EXPECT_EQ(dies[0].target, CAR);
	EXPECT_FALSE(destroyable->GetIsDead());
	EXPECT_EQ(race->GetPlayerData(RACER)->smashedTimes, 1u);

	car.Update(0.0f);
	const auto back = Capture([&] { car.Update(2.5f); });
	ASSERT_EQ(SentGameMessages<GameMessages::Resurrect>(back).size(), 1u);
	EXPECT_EQ(destroyable->GetHealth(), 1);

	// Not a racer's car: smashed
	info.lot = 8092;
	Entity stray(CAR + 1, info);
	stray.AddComponent<PossessableComponent>(-1)->SetPossessor(BYSTANDER);
	auto* const strayDestroyable = stray.AddComponent<DestroyableComponent>(-1);
	strayDestroyable->SetMaxHealth(1.0f);
	strayDestroyable->SetHealth(1);
	Game::entityManager->_addEntity(&stray);
	EXPECT_FALSE(strayDestroyable->WreckIfRaceCar());
	EXPECT_TRUE(destroyable->WreckIfRaceCar());

	Game::entityManager->_removeEntity(CAR + 1);
	Game::entityManager->_removeEntity(CAR);
	Game::zoneManager->_setZoneControlObject(nullptr);
}

// Where a racer goes when they leave: the race's own world (1203 -> 1200, 1261 -> 1260, ...); a race whose world the
// server lacks (the gate rush maps 312/314, no zone 310) sends each racer back to their last world that was not an
// instance (the prototype hub they joined from) when the server has it, else to Nimbus Station
TEST_F(RacingReceivedTests, ARacerLeavesForTheRacesWorldOrWhereTheyCameFrom) {
	EXPECT_EQ(RacingControlComponent::ExitZone(1200, 1810, true), 1200u);
	EXPECT_EQ(RacingControlComponent::ExitZone(1260, 1100, true), 1260u);
	EXPECT_EQ(RacingControlComponent::ExitZone(0, 1810, true), 1810u);
	EXPECT_EQ(RacingControlComponent::ExitZone(0, 1810, false), 1200u);
	EXPECT_EQ(RacingControlComponent::ExitZone(0, 0, false), 1200u);
	// This test world has no zone 310 and the racer has no last world: Nimbus Station
	EXPECT_EQ(race->ExitZone(*racer), 1200u);
}

// VehicleGetCurrentLap: the lap the racer or their car is on, from 1; 0 for someone not racing
TEST_F(RacingReceivedTests, CurrentLapCountsFromOne) {
	EXPECT_EQ(race->GetCurrentLap(RACER), 1u);
	EXPECT_EQ(race->GetCurrentLap(CAR), 1u);
	race->GetPlayerData(RACER)->lap = 2;
	EXPECT_EQ(race->GetCurrentLap(RACER), 3u);
	EXPECT_EQ(race->GetCurrentLap(BYSTANDER), 0u);
}
