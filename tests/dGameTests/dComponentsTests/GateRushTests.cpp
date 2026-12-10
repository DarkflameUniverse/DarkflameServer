#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GateRushComponent.h"
#include "ScriptMessages.h"
#include "ReplicaLiveBits.h"

#include <algorithm>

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
