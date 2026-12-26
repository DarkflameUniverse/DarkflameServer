#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "PossessableComponent.h"

#include <memory>
#include <vector>

namespace {
	struct SentPacket {
		std::vector<uint8_t> bytes{};
		SystemAddress address{};
		bool broadcast{};
	};

	class RecordingServer final : public dServerMock {
	public:
		std::vector<SentPacket> packets{};

		void Send(RakNet::BitStream& bitStream, const SystemAddress& sysAddr, bool broadcast) override {
			packets.push_back({ { bitStream.GetData(), bitStream.GetData() + bitStream.GetNumberOfBytesUsed() }, sysAddr, broadcast });
		}
	};

	SystemAddress MakeAddress(const uint16_t port) {
		SystemAddress address{};
		address.binaryAddress = 0x0100007F;
		address.port = port;
		return address;
	}
}

class ControllablePhysicsTest : public GameDependenciesTest {
protected:
	// Creating entities looks up their components in the client database
	static void SetUpTestSuite() {
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	}

	void SetUp() override {
		SetUpDependencies();
		delete Game::server;
		server = new RecordingServer();
		Game::server = server;

		player = Game::entityManager->CreateEntity(info);
		player->SetIsGhostingCandidate(false); // as real players are
		character = std::make_unique<Character>(1, nullptr);
		player->AddComponent<CharacterComponent>(-1, character.get(), owner);
		playerPhysics = player->AddComponent<ControllablePhysicsComponent>(-1);
	}

	void TearDown() override {
		TearDownDependencies();
	}

	std::vector<SentPacket> Construct(Entity& entity, const SystemAddress& client) {
		server->packets.clear();
		Game::entityManager->ConstructEntity(&entity, client);
		return server->packets;
	}

	std::vector<SentPacket> Serialize(Entity& entity) {
		server->packets.clear();
		Game::entityManager->SerializeEntity(entity);
		Game::entityManager->UpdateEntities(0.0f);
		return server->packets;
	}

	// The speed multiplier in a serialization, or 0 if it has none. Entities here have no components before their physics
	// other than possessable.
	static float ReadSpeed(const Entity& entity, SentPacket packet) {
		RakNet::BitStream stream(packet.bytes.data(), packet.bytes.size(), false);
		stream.IgnoreBytes(3); // packet ID and network ID
		bool hasParentInfo{}, hasPossessableInfo{}, hasSpeed{};
		float gravityScale{}, speedMultiplier{};
		stream.Read(hasParentInfo);
		if (entity.GetComponent<PossessableComponent>()) stream.Read(hasPossessableInfo);
		EXPECT_FALSE(hasParentInfo || hasPossessableInfo);
		stream.Read(hasSpeed);
		if (hasSpeed) {
			stream.Read(gravityScale);
			stream.Read(speedMultiplier);
			EXPECT_EQ(gravityScale, 0.5f);
		}
		return speedMultiplier;
	}

	const SystemAddress owner = MakeAddress(1001);
	const SystemAddress observer = MakeAddress(1002);
	RecordingServer* server{};
	std::unique_ptr<Character> character;
	Entity* player{};
	ControllablePhysicsComponent* playerPhysics{};
};

TEST_F(ControllablePhysicsTest, OnlyTheOwnerIsSerializedTheirRealSpeed) {
	Construct(*player, observer);
	playerPhysics->SetGravityScale(0.5f);
	Serialize(*player);

	playerPhysics->SetPosition(NiPoint3(1.0f, 2.0f, 3.0f));
	playerPhysics->SetSpeedMultiplier(1.0f);
	const auto unboosted = Serialize(*player);

	playerPhysics->SetPosition(NiPoint3(4.0f, 5.0f, 6.0f));
	playerPhysics->SetPosition(NiPoint3(1.0f, 2.0f, 3.0f));
	playerPhysics->SetSpeedMultiplier(1.5f);
	const auto boosted = Serialize(*player);

	// One packet for the owner, and one broadcast to everyone except them
	ASSERT_EQ(boosted.size(), 2u);
	EXPECT_FALSE(boosted[0].broadcast);
	EXPECT_EQ(boosted[0].address, owner);
	EXPECT_EQ(ReadSpeed(*player, boosted[0]), 1.5f);
	EXPECT_TRUE(boosted[1].broadcast);
	EXPECT_EQ(boosted[1].address, owner);
	EXPECT_EQ(ReadSpeed(*player, boosted[1]), 1.0f);

	// Nothing around the multiplier was changed
	ASSERT_EQ(unboosted.size(), 2u);
	EXPECT_EQ(boosted[1].bytes, unboosted[1].bytes);
}

TEST_F(ControllablePhysicsTest, NothingIsHiddenWhenTheSpeedIsNotSerialized) {
	Construct(*player, observer);
	playerPhysics->SetSpeedMultiplier(1.5f);
	Serialize(*player);

	playerPhysics->SetPosition(NiPoint3(1.0f, 2.0f, 3.0f));
	const auto packets = Serialize(*player);
	ASSERT_EQ(packets.size(), 2u);
	EXPECT_EQ(ReadSpeed(*player, packets[0]), 0.0f);
	EXPECT_EQ(packets[0].bytes, packets[1].bytes);
}

TEST_F(ControllablePhysicsTest, OnlyTheOwnerIsConstructedWithTheirRealSpeed) {
	const auto unboosted = Construct(*player, observer);
	playerPhysics->SetSpeedMultiplier(1.5f);
	const auto forObserver = Construct(*player, observer);
	const auto forOwner = Construct(*player, owner);

	ASSERT_EQ(unboosted.size(), 1u);
	ASSERT_EQ(forObserver.size(), 1u);
	ASSERT_EQ(forOwner.size(), 1u);
	EXPECT_EQ(forObserver[0].bytes, unboosted[0].bytes);
	EXPECT_NE(forOwner[0].bytes, unboosted[0].bytes);
}

TEST_F(ControllablePhysicsTest, TheRiderIsSentTheRealSpeedOfTheirMount) {
	auto* const mount = Game::entityManager->CreateEntity(info);
	mount->SetIsGhostingCandidate(false);
	auto* const possessable = mount->AddComponent<PossessableComponent>(1);
	auto* const mountPhysics = mount->AddComponent<ControllablePhysicsComponent>(-1);
	mountPhysics->SetGravityScale(0.5f);
	mountPhysics->SetSpeedMultiplier(1.5f);
	Construct(*mount, observer);

	// Nobody is riding it
	EXPECT_EQ(Serialize(*mount).size(), 1u);

	// The new possessor is serialized too, so only check that the speed is sent again and who to
	possessable->SetPossessor(player->GetObjectID());
	const auto packets = Serialize(*mount);
	ASSERT_EQ(packets.size(), 2u);
	EXPECT_EQ(packets[0].address, owner);
	EXPECT_FALSE(packets[0].broadcast);
	EXPECT_NE(packets[0].bytes, packets[1].bytes);
}
