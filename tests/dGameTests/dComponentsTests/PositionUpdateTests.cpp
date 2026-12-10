// What the server does with a player's position update: the player's physics, the vehicle or mount they possess, the
// distance statistics, the ghost reference point, the serialization sent and the notification for the scripts. Written
// against the code that handled it in Entity, so the move into the physics components keeps the order and the bytes.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <functional>

#include "BitStream.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GhostComponent.h"
#include "HavokVehiclePhysicsComponent.h"
#include "MessageIdentifiers.h"
#include "PositionUpdate.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "ReplicaLiveBits.h"
#include "SimplePhysicsComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// The static notification has no way to remove an observer: one observer, calling whatever the running test set
	std::function<void(Entity*, const PositionUpdate&)>* g_Observer = nullptr;
	void HookNotification() {
		static bool hooked = false;
		if (hooked) return;
		hooked = true;
		Entity::OnPlayerPositionUpdate += [](Entity* const player, const PositionUpdate& update) {
			if (g_Observer && *g_Observer) (*g_Observer)(player, update);
		};
	}
}

class PositionUpdateTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID CAR = 0x1000000000000040LL;
	static constexpr LWOOBJID MOUNT = 0x1000000000000041LL;
	static constexpr uint16_t PLAYER_NET = 10;
	static constexpr uint16_t CAR_NET = 11;
	static constexpr uint16_t MOUNT_NET = 12;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> car;
	std::unique_ptr<Entity> mount;
	std::unique_ptr<Character> character;
	CharacterComponent* characterComponent{};
	ControllablePhysicsComponent* physics{};
	GhostComponent* ghost{};
	PossessorComponent* possessor{};
	std::function<void(Entity*, const PositionUpdate&)> observer;

	void SetUp() override {
		SetUpDependencies();
		HookNotification();
		g_Observer = &observer;
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		CDClientDatabase::ExecuteDML("INSERT INTO PossessableComponent VALUES (-1, 1, 0, 0);"); // attached
		CDClientDatabase::ExecuteDML("INSERT INTO PossessableComponent VALUES (-2, 2, 0, 0);"); // not attached
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();

		info.lot = 1;
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetNetworkId(PLAYER_NET);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->InitializeStatisticsFromString("");
		physics = player->AddComponent<ControllablePhysicsComponent>(-1);
		ghost = player->AddComponent<GhostComponent>(-1);
		possessor = player->AddComponent<PossessorComponent>(-1);

		info.lot = 8092;
		car = std::make_unique<Entity>(CAR, info);
		car->SetNetworkId(CAR_NET);
		info.lot = 0;
		mount = std::make_unique<Entity>(MOUNT, info);
		mount->SetNetworkId(MOUNT_NET);
		for (auto* const entity : { player.get(), car.get(), mount.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		g_Observer = nullptr;
		for (const auto id : { PLAYER, CAR, MOUNT }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		mount.reset();
		car.reset();
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	static dServerMock& Mock() { return *dynamic_cast<dServerMock*>(Game::server); }

	HavokVehiclePhysicsComponent* MakeCar() {
		car->AddComponent<PossessableComponent>(-1)->LoadDataFromTemplate();
		return car->AddComponent<HavokVehiclePhysicsComponent>(-1);
	}

	ControllablePhysicsComponent* MakeMount(const bool attached = true) {
		mount->AddComponent<PossessableComponent>(attached ? -1 : -2)->LoadDataFromTemplate();
		return mount->AddComponent<ControllablePhysicsComponent>(-1);
	}

	void Possess(Entity& what) {
		auto* const possessable = what.GetComponent<PossessableComponent>();
		possessable->SetPossessor(PLAYER);
		possessor->SetPossessable(what.GetObjectID());
	}

	// Takes what is dirty off every component, as a frame that sent it would
	void Settle() {
		Game::entityManager->UpdateEntities(0.0f);
		Mock().ClearSentPackets();
	}

	static PositionUpdate Update() {
		PositionUpdate update;
		update.position = NiPoint3(3.0f, 4.0f, 5.0f);
		update.rotation = NiQuaternion(0.0f, 0.0f, 0.0f, 1.0f);
		update.onGround = false;
		update.velocity = NiPoint3(1.0f, 0.5f, -2.0f);
		update.angularVelocity = NiPoint3(0.0f, 0.25f, 0.0f);
		update.remoteInputInfo.m_RemoteInputX = 0.5f;
		update.remoteInputInfo.m_RemoteInputY = -1.0f;
		update.remoteInputInfo.m_IsPowersliding = true;
		update.remoteInputInfo.m_IsModified = true;
		return update;
	}

	void Process(PositionUpdate& update) { physics->ProcessPositionUpdate(update); }

	// The network ids of the serialization packets the next frame sends, in order
	std::vector<uint16_t> SerializedNext() {
		Mock().ClearSentPackets();
		Game::entityManager->UpdateEntities(0.0f);
		std::vector<uint16_t> ids;
		for (const auto& packet : Mock().GetSentPackets()) {
			RakNet::BitStream stream(const_cast<uint8_t*>(packet.bytes.data()), packet.bytes.size(), false);
			uint8_t id{};
			uint16_t network{};
			stream.Read(id);
			stream.Read(network);
			if (id == ID_REPLICA_MANAGER_SERIALIZE) ids.push_back(network);
		}
		return ids;
	}
};

// The character's own update: everything the client said goes on its physics, in the bits live wrote
TEST_F(PositionUpdateTests, PlayerUpdateIsWrittenToThePlayersPhysics) {
	Settle();
	auto update = Update();
	Process(update);

	EXPECT_EQ(physics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(physics->GetRotation(), NiQuaternion(0.0f, 0.0f, 0.0f, 1.0f));
	EXPECT_FALSE(physics->GetIsOnGround());
	EXPECT_FALSE(physics->GetIsOnRail());
	EXPECT_EQ(physics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(physics->GetAngularVelocity(), NiPoint3(0.0f, 0.25f, 0.0f));
	EXPECT_FALSE(physics->GetHasLocalSpaceInfo());

	// Dirty: the next serialization has the position block
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ PLAYER_NET }));
	// ...and only once
	EXPECT_TRUE(SerializedNext().empty());
}

// Nothing changed: the player is still sent (the update itself queues it), with the position block clean
TEST_F(PositionUpdateTests, AnUpdateThatChangesNothingStillQueuesTheSerialization) {
	auto update = Update();
	Process(update);
	Settle();
	Process(update);
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ PLAYER_NET }));
}

TEST_F(PositionUpdateTests, PlayerUpdateBitsAreByteForByte) {
	Settle();
	auto update = Update();
	Process(update);
	RakNet::BitStream stream;
	physics->Serialize(stream, false);
	EXPECT_EQ(ReplicaLiveBits::Of(stream), "010000000000000000000000000000000000100000000000000000100000001000000000000000000000010000000010000000000000000000000101000000100000000000000000000000000000000000000000000000000000000000000000000000000000000000000100000000011111100000000000000000000000000000000001000000000000000010000000001111110000000000000000000000000011111100000000000000000000000011000000100000000000000000000000000000000000000000000000010000000001111100000000000000000000000000000000000");
}

TEST_F(PositionUpdateTests, TheGhostReferenceFollowsThePlayersPosition) {
	auto update = Update();
	Process(update);
	EXPECT_EQ(ghost->GetOriginGhostReferencePoint(), NiPoint3(3.0f, 4.0f, 5.0f));
}

// The distance is counted from where the player was, before the position changes
TEST_F(PositionUpdateTests, MetersAreCountedFromTheOldPosition) {
	physics->SetPosition(NiPoint3(0.0f, 0.0f, 0.0f));
	player->SetPosition(NiPoint3(0.0f, 0.0f, 0.0f));
	PositionUpdate update;
	update.position = NiPoint3(10.0f, 0.0f, 0.0f);
	Process(update);
	update.position = NiPoint3(10.0f, 0.0f, 4.0f);
	Process(update);
	EXPECT_EQ(characterComponent->StatisticsToString(), "0;0;0;0;0;0;0;0;0;0;0;14;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;");
}

// The scripts hear of the update last: the player already has the position, the ghost point and the queued serialization
TEST_F(PositionUpdateTests, TheNotificationComesAfterTheRest) {
	Settle();
	bool heard = false;
	NiPoint3 positionThen, ghostThen;
	std::vector<uint16_t> serializedThen;
	observer = [&](Entity* const who, const PositionUpdate& update) {
		heard = true;
		EXPECT_EQ(who, player.get());
		positionThen = physics->GetPosition();
		ghostThen = ghost->GetOriginGhostReferencePoint();
		serializedThen = SerializedNext();
		EXPECT_EQ(update.position, NiPoint3(3.0f, 4.0f, 5.0f));
	};
	auto update = Update();
	Process(update);
	EXPECT_TRUE(heard);
	EXPECT_EQ(positionThen, NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(ghostThen, NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(serializedThen, std::vector<uint16_t>({ PLAYER_NET }));
}

// The notification gets the update as the player's physics has it: a local space position is the world position
TEST_F(PositionUpdateTests, TheNotificationGetsTheUpdateWithItsWorldPosition) {
	info.lot = 0;
	info.pos = NiPoint3(100.0f, 0.0f, 0.0f);
	Entity platform(0x40040000000aa01LL, info);
	platform.AddComponent<SimplePhysicsComponent>(-1);
	Game::entityManager->_addEntity(&platform);
	NiPoint3 heardAt;
	LocalSpaceInfo heardLocal;
	observer = [&](Entity*, const PositionUpdate& update) { heardAt = update.position; heardLocal = update.localSpaceInfo; };
	auto update = Update();
	update.hasLocalSpaceInfo = true;
	update.localSpaceInfo.objectId = platform.GetObjectID();
	update.localSpaceInfo.position = NiPoint3(-1.0f, 2.0f, 1.0f);
	update.localSpaceInfo.linearVelocity = NiPoint3(0.5f, 0.0f, 0.0f);
	Process(update);
	EXPECT_EQ(heardAt, NiPoint3(99.0f, 2.0f, 1.0f));
	EXPECT_EQ(heardLocal, update.localSpaceInfo);
	EXPECT_EQ(physics->GetPosition(), NiPoint3(99.0f, 2.0f, 1.0f));
	EXPECT_TRUE(physics->GetHasLocalSpaceInfo());
	EXPECT_EQ(physics->GetLocalSpaceInfo(), update.localSpaceInfo);
	Game::entityManager->_removeEntity(platform.GetObjectID());
}

TEST_F(PositionUpdateTests, ARailRiderIsOnRail) {
	Settle();
	auto update = Update();
	update.onRail = true;
	update.onGround = true;
	Process(update);
	EXPECT_TRUE(physics->GetIsOnRail());
	EXPECT_TRUE(physics->GetIsOnGround());
	RakNet::BitStream stream;
	physics->Serialize(stream, false);
	EXPECT_EQ(ReplicaLiveBits::Of(stream), "010000000000000000000000000000000000100000000000000000100000001000000000000000000000010000000010000000000000000000000101000000100000000000000000000000000000000000000000000000000000000000000000000000000000000000000100000000011111100000000000000000000000000000000111000000000000000010000000001111110000000000000000000000000011111100000000000000000000000011000000100000000000000000000000000000000000000000000000010000000001111100000000000000000000000000000000000");
}

TEST_F(PositionUpdateTests, ANonPlayerIsNotMoved) {
	info.lot = 0;
	Entity npc(PLAYER + 5, info);
	auto* const npcPhysics = npc.AddComponent<ControllablePhysicsComponent>(-1);
	auto update = Update();
	npcPhysics->ProcessPositionUpdate(update);
	EXPECT_EQ(npcPhysics->GetPosition(), NiPoint3Constant::ZERO);
}

// In a race car: the car gets the position, the rest, and the player follows with the same one
TEST_F(PositionUpdateTests, ADriversUpdateGoesToTheCarAndThePlayerFollows) {
	auto* const havok = MakeCar();
	Possess(*car);
	Settle();
	Mock().ClearSentPackets();
	// A ping to give: none on the mock peer, so 0
	auto update = Update();
	Process(update);

	EXPECT_EQ(havok->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(havok->GetRotation(), NiQuaternion(0.0f, 0.0f, 0.0f, 1.0f));
	EXPECT_FALSE(havok->GetIsOnGround());
	EXPECT_FALSE(havok->GetIsOnRail());
	EXPECT_EQ(havok->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(havok->GetAngularVelocity(), NiPoint3(0.0f, 0.25f, 0.0f));

	// The player follows (the car is attached): same position, velocity kept
	EXPECT_EQ(physics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(physics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));

	// The car is sent first, then the player
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ CAR_NET, PLAYER_NET }));

	RakNet::BitStream stream;
	havok->Serialize(stream, false);
	EXPECT_EQ(ReplicaLiveBits::Of(stream), "00"); // already sent: nothing dirty
}

TEST_F(PositionUpdateTests, TheCarsBitsAreByteForByte) {
	auto* const havok = MakeCar();
	Possess(*car);
	Settle();
	auto update = Update();
	Process(update);
	RakNet::BitStream stream;
	havok->Serialize(stream, false);
	EXPECT_EQ(ReplicaLiveBits::Of(stream), "1000000000000000001000000010000000000000000000000100000000100000000000000000000001010000001000000000000000000000000000000000000000000000000000000000000000000000000000000000000001000000000111111000000000000000000000000000000000010000000000000000100000000011111100000000000000000000000000111111000000000000000000000000110000001000000000000000000000000000000000000000000000000100000000011111000000000000000000000000000000000010000000000000000000000000011111100000000000000001000000010111111110000000000000000000000000000000000");
}

// The car is driven while the player is not attached to it: the player's own velocity is zeroed and the player is not sent
TEST_F(PositionUpdateTests, AnUnattachedPossessionLeavesThePlayerStill) {
	auto* const mountPhysics = MakeMount(false);
	Possess(*mount);
	Settle();
	auto update = Update();
	Process(update);

	EXPECT_EQ(mountPhysics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(physics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(physics->GetVelocity(), NiPoint3Constant::ZERO);
	EXPECT_EQ(physics->GetAngularVelocity(), NiPoint3Constant::ZERO);
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ MOUNT_NET }));
}

// A mount (no vehicle physics): its controllable physics gets the position, with the player's
TEST_F(PositionUpdateTests, AMountedPlayersUpdateGoesToTheMountsPhysics) {
	auto* const mountPhysics = MakeMount();
	Possess(*mount);
	Settle();
	auto update = Update();
	update.onRail = true;
	Process(update);

	EXPECT_EQ(mountPhysics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(mountPhysics->GetRotation(), NiQuaternion(0.0f, 0.0f, 0.0f, 1.0f));
	EXPECT_FALSE(mountPhysics->GetIsOnGround());
	EXPECT_TRUE(mountPhysics->GetIsOnRail());
	EXPECT_EQ(mountPhysics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(mountPhysics->GetAngularVelocity(), NiPoint3(0.0f, 0.25f, 0.0f));
	EXPECT_FALSE(mountPhysics->GetHasLocalSpaceInfo());
	EXPECT_EQ(physics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ MOUNT_NET, PLAYER_NET }));
}

// A possession with nothing the server can move (no vehicle, no controllable physics): the update is dropped whole
TEST_F(PositionUpdateTests, APossessedThingWithNoPhysicsDropsTheUpdate) {
	mount->AddComponent<PossessableComponent>(-1)->LoadDataFromTemplate();
	Possess(*mount);
	Settle();
	auto update = Update();
	Process(update);
	EXPECT_EQ(physics->GetPosition(), NiPoint3Constant::ZERO);
	EXPECT_TRUE(SerializedNext().empty());
	EXPECT_EQ(characterComponent->StatisticsToString(), "0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;");
}

// The possessor names an object that is not (or no longer) in the world: the player is moved as if nothing was possessed
TEST_F(PositionUpdateTests, APossessionOfAnObjectThatIsGoneMovesThePlayer) {
	possessor->SetPossessable(0x1000000000000099LL);
	Settle();
	auto update = Update();
	Process(update);
	EXPECT_EQ(physics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ PLAYER_NET }));
}

// A car waiting for the client (the new flow: the possessor is on the car but not yet on the player) gets nothing; the
// player's update moves the player
TEST_F(PositionUpdateTests, ACarNotYetPossessedIsLeftAlone) {
	auto* const havok = MakeCar();
	car->GetComponent<PossessableComponent>()->SetPossessor(LWOOBJID_EMPTY);
	possessor->PossessWhenReady(CAR, ePossessionType::ATTACHED_VISIBLE);
	ASSERT_EQ(possessor->GetPossessable(), LWOOBJID_EMPTY);
	Settle();
	auto update = Update();
	Process(update);
	EXPECT_EQ(havok->GetPosition(), NiPoint3Constant::ZERO);
	EXPECT_EQ(physics->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(physics->GetVelocity(), NiPoint3(1.0f, 0.5f, -2.0f));
	EXPECT_EQ(SerializedNext(), std::vector<uint16_t>({ PLAYER_NET }));
}

// A player in a car on a platform (local space): the car gets the client's world position, the player the platform's
TEST_F(PositionUpdateTests, TheCarGetsTheClientsPositionNotTheLocalSpaceOne) {
	auto* const havok = MakeCar();
	Possess(*car);
	info.lot = 0;
	info.pos = NiPoint3(100.0f, 0.0f, 0.0f);
	Entity platform(0x40040000000aa01LL, info);
	platform.AddComponent<SimplePhysicsComponent>(-1);
	Game::entityManager->_addEntity(&platform);
	Settle();
	auto update = Update();
	update.hasLocalSpaceInfo = true;
	update.localSpaceInfo.objectId = platform.GetObjectID();
	update.localSpaceInfo.position = NiPoint3(-1.0f, 2.0f, 1.0f);
	Process(update);
	EXPECT_EQ(havok->GetPosition(), NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_EQ(physics->GetPosition(), NiPoint3(99.0f, 2.0f, 1.0f));
	Game::entityManager->_removeEntity(platform.GetObjectID());
}

// Racing: the distance is the driven one
TEST_F(PositionUpdateTests, ARacerCountsDrivenDistance) {
	MakeCar();
	Possess(*car);
	characterComponent->SetIsRacing(true);
	player->SetPosition(NiPoint3Constant::ZERO);
	PositionUpdate update;
	update.position = NiPoint3(0.0f, 0.0f, 30.0f);
	Process(update);
	EXPECT_EQ(characterComponent->StatisticsToString(), "0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;30;0;0;0;0;0;0;0;0;");
}
