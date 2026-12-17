// A phantom volume whose shape is not centred on its object (a known box with an offset) keeps the object where it is,
// and the volume moves and turns with the object: the modular platformer's bouncer pads, fans and vines
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "CDComponentsRegistryTable.h"
#include "CDPhysicsComponentTable.h"
#include "dpEntity.h"
#include "dpShapeBox.h"
#include "dpWorld.h"
#include "Entity.h"
#include "eReplicaComponentType.h"
#include "PhantomPhysicsComponent.h"

#include <memory>
#include <string>

class PhantomShapeOffsetTest : public GameDependenciesTest {
protected:
	static constexpr LOT PAD_LOT = 5852; // Test GP bouncer: its pad volume, testGP_pad_02
	static constexpr LOT FAN_LOT = 5861; // Test GP fan: modplat_fan_phantom
	static constexpr LOT VINE_LOT = 5875; // Test GP vine: modplat_chain_phantom
	const NiPoint3 wallSpot{ -130.04f, 200.47f, -564.19f }; // a place marker on the wall

	void SetUp() override {
		SetUpDependencies();
		AddPhantom(PAD_LOT, 2421, "miscellaneous\\testGP_pad_02.hkx", 7);
		AddPhantom(FAN_LOT, 2424, "miscellaneous\\modular\\modplat_fan_phantom.hkx", 1);
		AddPhantom(VINE_LOT, 2432, "miscellaneous\\modular\\modplat_chain_phantom.hkx", 1);
	}

	void TearDown() override {
		dpWorld::Shutdown();
		TearDownDependencies();
	}

	static void AddPhantom(const LOT lot, const int32_t id, const std::string& asset, const int32_t group) {
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::PHANTOM_PHYSICS) << 32 | static_cast<uint64_t>(lot), id);
		registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		CDPhysicsComponent row{};
		row.id = id;
		row.physicsAsset = asset;
		row.collisionGroup = group;
		CDClientManager::GetEntriesMutable<CDPhysicsComponentTable>().insert_or_assign(static_cast<uint32_t>(id), row);
	}

	std::unique_ptr<Entity> Piece(const LOT lot, const LWOOBJID id, const NiPoint3& pos, const NiQuaternion& rot = QuatUtils::IDENTITY) {
		EntityInfo pieceInfo = info;
		pieceInfo.lot = lot;
		pieceInfo.pos = pos;
		pieceInfo.rot = rot;
		return std::make_unique<Entity>(id, pieceInfo);
	}

	static const dpShapeBox& Box(const PhantomPhysicsComponent& phantom) {
		return *static_cast<const dpShapeBox*>(phantom.GetdpEntity()->GetShape());
	}

	static void ExpectNear(const NiPoint3& actual, const NiPoint3& expected) {
		EXPECT_NEAR(actual.x, expected.x, 1e-3f);
		EXPECT_NEAR(actual.y, expected.y, 1e-3f);
		EXPECT_NEAR(actual.z, expected.z, 1e-3f);
	}
};

// The pad's box is the asset's bounds, standing out in front of the piece; the object stays at its own position
TEST_F(PhantomShapeOffsetTest, PadVolumeStandsInFrontOfThePiece) {
	auto pad = Piece(PAD_LOT, 300, wallSpot);
	auto* const phantom = pad->AddComponent<PhantomPhysicsComponent>(2421);
	ASSERT_NE(phantom->GetdpEntity(), nullptr);
	ExpectNear(phantom->GetPosition(), wallSpot);
	ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(0.0f, -1.5262f, 2.7708f));
	EXPECT_NEAR(Box(*phantom).GetWidth() * 2.0f, 4.8f, 1e-3f);
	EXPECT_NEAR(Box(*phantom).GetHeight() * 2.0f, 4.1816f, 1e-3f);
	EXPECT_NEAR(Box(*phantom).GetDepth() * 2.0f, 5.5564f, 1e-3f);

	// A player on the side-scroller line, 2.45 in front of the wall, is in it; one behind the wall is not
	EXPECT_EQ(Box(*phantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y + 0.5f, -561.74f }), 0.0f);
	EXPECT_GT(Box(*phantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y + 0.5f, -566.0f }), 0.0f);
}

// The volume moves with the piece (as the place markers move it), every time
TEST_F(PhantomShapeOffsetTest, VolumeMovesWithThePiece) {
	const NiPoint3 spawn{ -111.31f, 185.23f, -470.0f }; // the bouncer control's first spawn
	auto pad = Piece(PAD_LOT, 301, spawn);
	auto* const phantom = pad->AddComponent<PhantomPhysicsComponent>(2421);
	ASSERT_NE(phantom->GetdpEntity(), nullptr);
	const NiPoint3 offset{ 0.0f, -1.5262f, 2.7708f };
	const NiPoint3 onSpawn{ spawn.x, spawn.y + 0.5f, spawn.z + 2.0f };
	EXPECT_EQ(Box(*phantom).SquaredDistanceTo(onSpawn), 0.0f);

	pad->SetPosition(wallSpot);
	ExpectNear(pad->GetPosition(), wallSpot);
	ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + offset);
	EXPECT_GT(Box(*phantom).SquaredDistanceTo(onSpawn), 0.0f);
	EXPECT_EQ(Box(*phantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y + 0.5f, -561.74f }), 0.0f);

	const NiPoint3 trashed{ wallSpot.x - 200.0f, wallSpot.y, wallSpot.z };
	pad->SetPosition(trashed);
	ExpectNear(phantom->GetdpEntity()->GetPosition(), trashed + offset);
	EXPECT_GT(Box(*phantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y + 0.5f, -561.74f }), 0.0f);
}

// The offset is along the piece's own axes: a piece turned around has its volume behind the old front
TEST_F(PhantomShapeOffsetTest, OffsetTurnsWithThePiece) {
	const auto halfTurn = NiQuaternion(0.0f, 0.0f, 1.0f, 0.0f); // 180 degrees about y
	auto pad = Piece(PAD_LOT, 302, wallSpot, halfTurn);
	auto* const phantom = pad->AddComponent<PhantomPhysicsComponent>(2421);
	ASSERT_NE(phantom->GetdpEntity(), nullptr);
	ExpectNear(phantom->GetPosition(), wallSpot);
	ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(0.0f, -1.5262f, -2.7708f));

	phantom->SetRotation(QuatUtils::IDENTITY);
	ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(0.0f, -1.5262f, 2.7708f));
}

// The fan's air and the vine's reach are their assets' bounds too
TEST_F(PhantomShapeOffsetTest, FanAndVineVolumes) {
	auto fan = Piece(FAN_LOT, 303, wallSpot);
	auto* const fanPhantom = fan->AddComponent<PhantomPhysicsComponent>(2424);
	ASSERT_NE(fanPhantom->GetdpEntity(), nullptr);
	ExpectNear(fanPhantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(0.025f, 1.0223f, 2.3623f));
	EXPECT_NEAR(Box(*fanPhantom).GetHeight() * 2.0f, 6.3418f, 1e-3f);
	EXPECT_EQ(Box(*fanPhantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y + 3.0f, -561.74f }), 0.0f);

	auto vine = Piece(VINE_LOT, 304, wallSpot);
	auto* const vinePhantom = vine->AddComponent<PhantomPhysicsComponent>(2432);
	ASSERT_NE(vinePhantom->GetdpEntity(), nullptr);
	ExpectNear(vinePhantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(0.0f, -11.5f, 1.7455f));
	EXPECT_NEAR(Box(*vinePhantom).GetHeight() * 2.0f, 10.5986f, 1e-3f);
	EXPECT_EQ(Box(*vinePhantom).SquaredDistanceTo({ wallSpot.x, wallSpot.y - 5.0f, -562.5f }), 0.0f);
}

// The object's replica sends its own position, not the volume's
TEST_F(PhantomShapeOffsetTest, ReplicaSendsTheObjectPosition) {
	auto pad = Piece(PAD_LOT, 305, wallSpot);
	auto* const phantom = pad->AddComponent<PhantomPhysicsComponent>(2421);
	RakNet::BitStream construction;
	phantom->Serialize(construction, true);
	bool hasPosition = false;
	NiPoint3 sent{};
	ASSERT_TRUE(construction.Read(hasPosition));
	ASSERT_TRUE(hasPosition);
	ASSERT_TRUE(construction.Read(sent.x));
	ASSERT_TRUE(construction.Read(sent.y));
	ASSERT_TRUE(construction.Read(sent.z));
	ExpectNear(sent, wallSpot);

	pad->SetPosition({ 1.0f, 2.0f, 3.0f });
	RakNet::BitStream update;
	phantom->Serialize(update, false);
	ASSERT_TRUE(update.Read(hasPosition));
	ASSERT_TRUE(hasPosition);
	ASSERT_TRUE(update.Read(sent.x));
	ASSERT_TRUE(update.Read(sent.y));
	ASSERT_TRUE(update.Read(sent.z));
	ExpectNear(sent, { 1.0f, 2.0f, 3.0f });
}

// The death planes in the platformer's water: thin slabs at the water line, the left one from the start of the level
// to its middle and the right one on to its end; a player standing on the bank is outside them
TEST_F(PhantomShapeOffsetTest, DeathPlanesLieInTheWater) {
	constexpr LOT LEFT_LOT = 5921;
	constexpr LOT RIGHT_LOT = 5922;
	AddPhantom(LEFT_LOT, 2449, "miscellaneous\\modular\\modplat_deathplane_left.hkx", 1);
	AddPhantom(RIGHT_LOT, 2450, "miscellaneous\\modular\\modplat_deathplane_right.hkx", 1);
	const NiPoint3 level{ -142.04f, 184.23f, -564.19f }; // both planes' place in the level

	auto left = Piece(LEFT_LOT, 305, level);
	auto* const leftPhantom = left->AddComponent<PhantomPhysicsComponent>(2449);
	ASSERT_NE(leftPhantom->GetdpEntity(), nullptr);
	ExpectNear(leftPhantom->GetdpEntity()->GetPosition(), level + NiPoint3(2.4f, -1.1795f, 2.4f));
	EXPECT_EQ(Box(*leftPhantom).SquaredDistanceTo({ -170.0f, 184.0f, -561.74f }), 0.0f);
	EXPECT_GT(Box(*leftPhantom).SquaredDistanceTo({ -100.0f, 184.0f, -561.74f }), 0.0f);
	EXPECT_GT(Box(*leftPhantom).SquaredDistanceTo({ -173.5f, 190.0f, -561.74f }), 0.0f); // its bank

	auto right = Piece(RIGHT_LOT, 306, level);
	auto* const rightPhantom = right->AddComponent<PhantomPhysicsComponent>(2450);
	ASSERT_NE(rightPhantom->GetdpEntity(), nullptr);
	ExpectNear(rightPhantom->GetdpEntity()->GetPosition(), level + NiPoint3(74.4f, -1.1795f, 2.4f));
	EXPECT_EQ(Box(*rightPhantom).SquaredDistanceTo({ -100.0f, 184.0f, -561.74f }), 0.0f);
	EXPECT_GT(Box(*rightPhantom).SquaredDistanceTo({ -106.02f, 189.99f, -561.75f }), 0.0f); // its bank
}

// The traps' death volumes: the fire over the burner and the spikes' strip, in front of the piece. Spawned by the
// traps control and moved by place and trash, so they follow the piece's moves and turns
TEST_F(PhantomShapeOffsetTest, TrapDeathVolumesFollowThePiece) {
	struct Case {
		LOT lot;
		int32_t id;
		const char* asset;
		NiPoint3 offset;
		NiPoint3 size;
	};
	const Case cases[] = {
		{ 5917, 2458, "miscellaneous\\modular\\modplat_fire_death.hkx", { 0.0f, 1.4186f, 3.2866f }, { 3.2f, 3.5694f, 2.9447f } },
		{ 5918, 2459, "miscellaneous\\modular\\modplat_spike_trap_death.hkx", { 0.0f, 1.2221f, 2.4f }, { 4.4735f, 0.72f, 4.4735f } },
	};
	const NiPoint3 spawn{ -104.31f, 185.53f, -470.0f }; // the traps control's first piece
	LWOOBJID objectID = 310;
	for (const auto& [lot, id, asset, offset, size] : cases) {
		SCOPED_TRACE(asset);
		AddPhantom(lot, id, asset, 1);
		auto trap = Piece(lot, objectID++, spawn);
		auto* const phantom = trap->AddComponent<PhantomPhysicsComponent>(id);
		ASSERT_NE(phantom->GetdpEntity(), nullptr);
		ExpectNear(phantom->GetdpEntity()->GetPosition(), spawn + offset);
		EXPECT_NEAR(Box(*phantom).GetWidth() * 2.0f, size.x, 1e-3f);
		EXPECT_NEAR(Box(*phantom).GetHeight() * 2.0f, size.y, 1e-3f);
		EXPECT_NEAR(Box(*phantom).GetDepth() * 2.0f, size.z, 1e-3f);
		const NiPoint3 inside{ 0.0f, offset.y + 0.3f, offset.z };
		EXPECT_EQ(Box(*phantom).SquaredDistanceTo(spawn + inside), 0.0f);
		EXPECT_GT(Box(*phantom).SquaredDistanceTo(spawn), 0.0f); // the piece's own spot

		// Placed on the wall
		trap->SetPosition(wallSpot);
		ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + offset);
		EXPECT_EQ(Box(*phantom).SquaredDistanceTo(wallSpot + inside), 0.0f);
		EXPECT_GT(Box(*phantom).SquaredDistanceTo(spawn + inside), 0.0f);

		// Turned around: the volume is behind the old front
		phantom->SetRotation(NiQuaternion(0.0f, 0.0f, 1.0f, 0.0f));
		ExpectNear(phantom->GetdpEntity()->GetPosition(), wallSpot + NiPoint3(-offset.x, offset.y, -offset.z));
	}
}
