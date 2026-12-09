// Updates of the physics components' blocks (controllable, simple, phantom) against live serializations from the 2014
// captures: for the same state, what the component writes must be the live bits. Each live sample names its capture
// and packet.
#include "GameDependencies.h"
#include <gtest/gtest.h>
#include <bit>

#include "CDClientDatabase.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "HavokVehiclePhysicsComponent.h"
#include "PhantomPhysicsComponent.h"
#include "PositionUpdate.h"
#include "ReplicaLiveBits.h"
#include "SimplePhysicsComponent.h"

using namespace ReplicaLiveBits;

class ReplicaLivePhysicsTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	// A player's controllable physics with nothing left to send
	ControllablePhysicsComponent* Player(Entity& player) {
		auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
		Serialized(*physics);
		return physics;
	}

	// Phantom physics reads the registry for its physics asset
	void ConnectRegistry() {
		if (CDClientDatabase::isConnected) return;
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	}
};

// Live (GruntMonkey, Avant Grove property, idx 1710): a player riding a moving platform. The frame with the velocity,
// no angular velocity, the platform as local space with the player's offset and velocity on it, not teleporting.
TEST_F(ReplicaLivePhysicsTest, ControllablePositionWithLocalSpaceIsLive) {
	info.lot = 1;
	Entity player(1152921510436607007, info);
	auto* const physics = Player(player);
	physics->SetPosition(NiPoint3(2.170372724533081f, 455.8273620605469f, -154.2427520751953f));
	physics->SetRotation(NiQuaternion(0.9152700901031494f, 0.0f, 0.4028407037258148f, 0.0f));
	physics->SetVelocity(NiPoint3(12.466020584106445f, 21.24822998046875f, 11.418292045593262f));
	physics->SetLocalSpace(true, LocalSpaceInfo{ 288300744895908578,
		NiPoint3(-6.695335388183594f, 0.39813232421875f, -4.7405548095703125f),
		NiPoint3(12.466020584106445f, 22.198230743408203f, 11.418292045593262f) });
	EXPECT_EQ(Serialized(*physics), FromHex("163e70a40e7e9e343253e1ac3000000002341ce3e00000000244f6a3fba4e88e82c1f95282a7626c82f12500000020000218206b60006c659f50594be0749d11d07ea56c5054ec4d904", 587));
	// Written once
	EXPECT_EQ(Serialized(*physics), "0000");
}

// Live (same capture, idx 1759): standing still on the platform. No velocity, and the local space without one.
TEST_F(ReplicaLivePhysicsTest, ControllablePositionWithStillLocalSpaceIsLive) {
	info.lot = 1;
	Entity player(1152921510436607007, info);
	auto* const physics = Player(player);
	physics->SetPosition(NiPoint3(8.167116165161133f, 455.82025146484375f, -148.87586975097656f));
	physics->SetRotation(NiQuaternion(0.8918008804321289f, 0.0f, 0.4524281322956085f, 0.0f));
	physics->SetLocalSpace(true, LocalSpaceInfo{ 288300744895908578,
		NiPoint3(-0.49082469940185547f, 0.753082275390625f, 0.8166351318359375f), NiPoint3Constant::ZERO });
	EXPECT_EQ(Serialized(*physics), FromHex("182ac0241fee8e34339e014c300000000a9a4e73e00000000104d643f8f1250000002000023026fddf0065201f8007a89f8", 395));
}

// Live (same capture, idx 1562): the bubble taken away. The bubble block alone, not in a bubble.
TEST_F(ReplicaLivePhysicsTest, ControllableBubbleEndIsLive) {
	info.lot = 1;
	Entity player(1152921510436607007, info);
	auto* const physics = Player(player);
	physics->ActivateBubbleBuff();
	Serialized(*physics);
	physics->DeactivateBubbleBuff();
	EXPECT_EQ(Serialized(*physics), FromHex("20", 5));
}

// Live (CheekyMonkey, travel to Gnarled Forest with the pirate cap, idx 869): a pickup radius of 10. The equipped item
// block alone, with the flying bit 0.
TEST_F(ReplicaLivePhysicsTest, ControllablePickupRadiusIsLive) {
	info.lot = 1;
	Entity player(1152921507004579166, info);
	auto* const physics = Player(player);
	physics->AddPickupRadiusScale(10.0f);
	EXPECT_EQ(Serialized(*physics), FromHex("4000081040", 37));
	EXPECT_EQ(Serialized(*physics), "0000");
}

// Live (CheekyMonkey, Ninjago treasure hunter, idx 15637): gravity and speed back to 1, written with a moving frame.
TEST_F(ReplicaLivePhysicsTest, ControllableCheatsResetWithFrameIsLive) {
	info.lot = 1;
	Entity player(1152921507004579166, info);
	auto* const physics = Player(player);
	physics->SetSpeedMultiplier(1.0f);
	physics->SetGravityScale(1.0f);
	physics->SetPosition(NiPoint3(15.50940227508545f, 213.97000122070312f, 42.5814208984375f));
	physics->SetRotation(NiQuaternion(0.890728771686554f, 0.0f, 0.45453527569770813f, 0.0f));
	physics->SetVelocity(NiPoint3(0.4374419152736664f, 1.3524796962738037f, 1.848096489906311f));
	EXPECT_EQ(Serialized(*physics), FromHex("8000401f8000401f98326784152f8554360532a4200000000d9b8e83e00000000cd06643fac7f1be7c1c3d5a7edb1dd87e0", 394));
}

// Live (GruntMonkey, Avant Gardens flags, idx 52000; LOT 5903, a moving quick build): the motion type changed to 4 and
// nothing else.
TEST_F(ReplicaLivePhysicsTest, SimpleMotionTypeIsLive) {
	info.lot = 5903;
	Entity mover(288300744896201135, info);
	auto* const physics = mover.AddComponent<SimplePhysicsComponent>(-1);
	Serialized(*physics);
	physics->SetPhysicsMotionState(4);
	EXPECT_EQ(Serialized(*physics), FromHex("410000000", 35));
	EXPECT_EQ(Serialized(*physics), "000");
}

// Live (FTP, Avant Gardens 2, idx 5153; LOT 16248, a property model): moved, with zero velocities written next to the
// frame.
TEST_F(ReplicaLivePhysicsTest, SimpleFrameWithVelocitiesIsLive) {
	info.lot = 16248;
	Entity model(288300744895895840, info);
	auto* const physics = model.AddComponent<SimplePhysicsComponent>(-1);
	Serialized(*physics);
	physics->SetVelocity(NiPoint3Constant::ZERO);
	physics->SetAngularVelocity(NiPoint3Constant::ZERO);
	physics->SetPosition(NiPoint3(-29.600000381469727f, 432.9599914550781f, -45.60000228881836f));
	physics->SetRotation(NiQuaternion(0.7071067690849304f, 0.0f, -0.7071067690849304f, 0.0f));
	EXPECT_EQ(Serialized(*physics), FromHex("80000000000000000000000000000000000000000000000039b99d983c2f5b086cecc6d8400000001e6086b7e00000001e6086a7e", 419));
}

// Live (GruntMonkey, Avant Gardens flags, idx 23283 and 22871; LOT 5958, a fan): the push switched on (35 along -x),
// then off.
TEST_F(ReplicaLivePhysicsTest, PhantomEffectOnAndOffIsLive) {
	ConnectRegistry();
	info.lot = 5958;
	Entity fan(288300744895893125, info);
	auto* const phantom = fan.AddComponent<PhantomPhysicsComponent>(-1);
	Serialized(*phantom);
	phantom->SetVolumeEffect({ "Push", "35", "-1", "0", "0" });
	EXPECT_EQ(Serialized(*phantom), FromHex("600000000000018848000066100000000000000000", 165));
	phantom->SetPhysicsEffectActive(false);
	EXPECT_EQ(Serialized(*phantom), FromHex("4", 3));
	EXPECT_EQ(Serialized(*phantom), "00");
}

// Live (GruntMonkey, Velocity Lane orbs, idx 1903; LOT 8092, a race car): an update without a new frame. The frame flag
// and the trailing flag, both 0 (364 such vehicle updates).
TEST_F(ReplicaLivePhysicsTest, VehicleUpdateWithoutFrameIsLive) {
	ConnectRegistry();
	info.lot = 8092;
	Entity car(288300744895900400, info);
	auto* const physics = car.AddComponent<HavokVehiclePhysicsComponent>(-1);
	Serialized(*physics);
	EXPECT_EQ(Serialized(*physics), FromHex("0", 2));
}

namespace {
	float F(const uint32_t bits) { return std::bit_cast<float>(bits); }
}

// Live (GruntMonkey, Velocity Lane orbs; LOT 8092, a race car): the driver's ping (81 ms) in the remote input info of
// every frame (idx 3286, the frame, both velocities, steering, not teleporting, wheels not locked), and 0 in the
// construction (idx 1780, the car at its start, wheels not locked; its end behavior is random)
TEST_F(ReplicaLivePhysicsTest, VehicleFrameCarriesTheDriversPing) {
	ConnectRegistry();
	info.lot = 8092;
	Entity car(288300744896007686, info);
	auto* const physics = car.AddComponent<HavokVehiclePhysicsComponent>(-1);
	physics->SetPosition(NiPoint3(F(0xc18ef99c), F(0x436e44aa), F(0x40ac8c98)));
	physics->SetRotation(NiQuaternion(F(0x3f36beac), F(0x00000000), F(0xbf3346fb), F(0x00000000)));
	physics->SetRemoteInputPing(81.0f);
	const auto construction = Serialized(*physics, true);
	const auto live = FromHex("ce7cc760d5223721cc465620000000007da319df80000000565f1b1fc2000000000000000000000000004", 339);
	ASSERT_EQ(construction.size(), live.size());
	EXPECT_EQ(construction.substr(0, 329), live.substr(0, 329));
	EXPECT_EQ(construction.substr(337), live.substr(337));

	physics->SetPosition(NiPoint3(F(0xc4065d48), F(0x436e8974), F(0x437762e7)));
	physics->SetRotation(NiQuaternion(F(0x3f7e641e), F(0x39ebe168), F(0x3dd8064d), F(0x3d1979f7)));
	physics->SetVelocity(NiPoint3(F(0x41c4fb58), F(0x3ef204ce), F(0x42db1305)));
	physics->SetAngularVelocity(NiPoint3(F(0xbd1bb8b9), F(0x3e87c86f), F(0xbe42520c)));
	RemoteInputInfo input;
	input.m_RemoteInputX = F(0xbf800000);
	input.m_RemoteInputY = F(0xbe7f9c4d);
	physics->SetRemoteInputInfo(input);
	EXPECT_EQ(Serialized(*physics), FromHex("a42e83623a44b721f3b13ba1b470f59ca6836c1efbbc8c9e8f323f1fd58fbc441ce04f23e0513db42dcdc0ddeb7e4439f0629215f20001017e9b38ff7c000051210", 523));
}

// Live (GruntMonkey, Velocity Lane orbs; LOT 8092): the driver's client said its wheels were locked with extra friction
// (VehicleSetWheelLockState) and the car's updates wrote the wheel lock option and its extra friction (idx 1901, no new
// frame) until it said they were unlocked; a construction while locked (idx 1845) ends with them too
TEST_F(ReplicaLivePhysicsTest, VehicleWheelLockIsLive) {
	ConnectRegistry();
	info.lot = 8092;
	Entity car(288300744896007686, info);
	auto* const physics = car.AddComponent<HavokVehiclePhysicsComponent>(-1);
	Serialized(*physics);
	physics->SetWheelLock(true, true);
	EXPECT_EQ(Serialized(*physics), "011");
	EXPECT_TRUE(Serialized(*physics, true).ends_with("111"));
	physics->SetWheelLock(false, true);
	EXPECT_EQ(Serialized(*physics), "00");
}
