#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "RacingControlComponent.h"
#include "SimplePhysicsComponent.h"
#include "Zone.h"

#include <vector>

// The racing control's construction and the parts of a race other races share (the racing base's blocks, the reset
// points along the path, a smashed car's reset)
class RacingControlTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID RACE = 70368744177662;
	static constexpr LWOOBJID RACER = 0x1000000000000001LL;
	static constexpr LWOOBJID CAR = 0x1000000000000040LL;

	std::unique_ptr<Entity> raceEntity;
	RacingControlComponent* race{};

	void SetUp() override {
		SetUpDependencies();
		raceEntity = std::make_unique<Entity>(RACE, info);
		race = raceEntity->AddComponent<RacingControlComponent>(-1);
		Game::entityManager->_addEntity(raceEntity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(RACE);
		raceEntity.reset();
		TearDownDependencies();
	}

	static void AddRacer(RacingControlComponent& to, const LWOOBJID playerID, const LWOOBJID vehicleID) {
		RacingPlayerInfo racing{};
		racing.playerID = playerID;
		racing.vehicleID = vehicleID;
		to.m_RacingPlayers.push_back(racing);
	}

	static std::vector<RacingPlayerInfo>& Racers(RacingControlComponent& of) { return of.m_RacingPlayers; }

	dServerMock& Mock() { return *static_cast<dServerMock*>(Game::server); }
};

// The activity's players, the loading count, the loading players, the ranks, then the laps and the path (construction
// only) and the results
TEST_F(RacingControlTests, ConstructionIsTheRaceBaseThenTheLapsAndPath) {
	// The base alone, from another race that has not written anything yet either
	Entity otherEntity(RACE + 1, info);
	RakNet::BitStream base;
	otherEntity.AddComponent<RacingControlComponent>(-1)->WriteRaceBase(base, true);

	RakNet::BitStream stream;
	race->Serialize(stream, true);
	ASSERT_GT(stream.GetNumberOfBitsUsed(), base.GetNumberOfBitsUsed());

	// No racers: the activity's players (none), the loading count (0), no loading players left, no ranks
	bool flag{};
	uint32_t players{};
	uint16_t loading{};
	ASSERT_TRUE(stream.Read(flag));
	EXPECT_TRUE(flag);
	ASSERT_TRUE(stream.Read(players));
	EXPECT_EQ(players, 0u);
	ASSERT_TRUE(stream.Read(flag));
	EXPECT_TRUE(flag);
	ASSERT_TRUE(stream.Read(loading));
	EXPECT_EQ(loading, 0);
	ASSERT_TRUE(stream.Read(flag));
	if (flag) {
		ASSERT_TRUE(stream.Read(flag));
		EXPECT_FALSE(flag);
	}
	ASSERT_TRUE(stream.Read(flag));
	EXPECT_FALSE(flag); // no ranks
	EXPECT_EQ(stream.GetReadOffset(), base.GetNumberOfBitsUsed());

	// The laps and the path
	uint16_t laps{};
	uint16_t length{};
	ASSERT_TRUE(stream.Read(flag));
	EXPECT_TRUE(flag);
	ASSERT_TRUE(stream.Read(laps));
	EXPECT_EQ(laps, 3);
	ASSERT_TRUE(stream.Read(length));
	std::u16string path;
	for (uint16_t i = 0; i < length; i++) {
		char16_t character{};
		ASSERT_TRUE(stream.Read(character));
		path += character;
	}
	EXPECT_EQ(path, u"MainPath");

	// No results
	ASSERT_TRUE(stream.Read(flag));
	EXPECT_FALSE(flag);
	EXPECT_EQ(stream.GetReadOffset(), stream.GetNumberOfBitsUsed());
}

TEST_F(RacingControlTests, UpdatesHaveNoLapsOrPath) {
	RakNet::BitStream construction;
	race->Serialize(construction, true);
	RakNet::BitStream base;
	race->WriteRaceBase(base, false);
	RakNet::BitStream update;
	race->Serialize(update, false);
	// The base, the laps flag (0) and the results flag (0)
	EXPECT_EQ(update.GetNumberOfBitsUsed(), base.GetNumberOfBitsUsed() + 2);
}

// The reset points: a car near the next point of the path makes it the racer's, a reset node moves where the car comes
// back; the caller hears of each point reached
TEST_F(RacingControlTests, ResetPointsFollowTheCar) {
	Path path;
	path.pathName = "MainPath";
	for (int i = 0; i < 4; i++) {
		auto& waypoint = path.pathWaypoints.emplace_back();
		waypoint.position = NiPoint3(0.0f, 0.0f, 100.0f * static_cast<float>(i));
		waypoint.racing.isResetNode = i != 2;
	}

	info.pos = NiPoint3(0.0f, 0.0f, 105.0f);
	Entity car(CAR, info);
	car.AddComponent<SimplePhysicsComponent>(-1)->SetPosition(NiPoint3(0.0f, 0.0f, 105.0f));
	RacingPlayerInfo player{};
	std::vector<uint32_t> reached;
	const auto onReached = [&reached](const uint32_t index) { reached.push_back(index); return true; };

	RacingControlComponent::ScanResetPoints(player, car, path, onReached);
	EXPECT_EQ(player.respawnIndex, 1u);
	EXPECT_EQ(player.respawnPosition, NiPoint3(0.0f, 5.0f, 100.0f));
	EXPECT_EQ(reached, std::vector<uint32_t>{ 1 });

	// Point 2 is not a reset node: the racer passes it, the car still comes back at point 1
	car.SetPosition(NiPoint3(0.0f, 0.0f, 205.0f));
	RacingControlComponent::ScanResetPoints(player, car, path, onReached);
	EXPECT_EQ(player.respawnIndex, 2u);
	EXPECT_EQ(player.respawnPosition, NiPoint3(0.0f, 5.0f, 100.0f));

	// Far from every point: nothing
	car.SetPosition(NiPoint3(500.0f, 0.0f, 500.0f));
	RacingControlComponent::ScanResetPoints(player, car, path, onReached);
	EXPECT_EQ(player.respawnIndex, 2u);
	EXPECT_EQ(reached.size(), 2u);
}

// A racing control's smashed car is reset by the clients: every client is told to reset the racer
TEST_F(RacingControlTests, ASmashedCarIsResetByTheClients) {
	AddRacer(*race, RACER, CAR);
	Entity car(CAR, info);
	Mock().ClearSentPackets();
	race->MoveToLastReset(Racers(*race)[0], car);
	const auto sent = Mock().GetSentGameMessages();
	ASSERT_GE(sent.size(), 1u);
	EXPECT_EQ(sent[0].msgId, MessageType::Game::RACING_RESET_PLAYER_TO_LAST_RESET);
	EXPECT_EQ(sent[0].target, RACE);
	EXPECT_TRUE(sent[0].broadcast);
	LWOOBJID player{};
	ASSERT_TRUE(sent[0].data->Read(player));
	EXPECT_EQ(player, RACER);
}

// Whatever asks for the race of an object finds its racing control; an object without one has no race
TEST_F(RacingControlTests, TheRaceOfAnObjectIsItsRacingControl) {
	EXPECT_EQ(RacingControlComponent::Of(raceEntity.get()), race);
	Entity none(RACE + 1, info);
	EXPECT_EQ(RacingControlComponent::Of(&none), nullptr);
	EXPECT_EQ(RacingControlComponent::Of(nullptr), nullptr);
}
