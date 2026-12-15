// Moving platform subcomponents: which one the client picks from the level config, the simple mover as live
// constructed it (a NJ monastery cave counterweight, LOT 16141), and a simple mover's trip timing.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <bit>

#include <glm/gtc/quaternion.hpp>

#include "BitStream.h"
#include "CDClientDatabase.h"
#include "Entity.h"
#include "GameMessages.h"
#include "ReceivedMsg.h"
#include "02_server/Map/njhub/EarthTransPillars.h"
#include "02_server/Map/njhub/FireTransRocks.h"
#include "02_server/Map/njhub/FallingTile.h"
#include "EffectsMessages.h"
#include "LDFFormat.h"
#include "MovementMessages.h"
#include "MovingPlatformComponent.h"
#include "02_server/Map/General/SimpleOnceOnlyMoverSpinnerEvent.h"
#include "ai/AG/AgStagePlatforms.h"
#include "ai/MINIGAME/ShootingGallery/ShootingGalleryTypes.h"
#include "ai/MINIGAME/ShootingGallery/SgTarget.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "ScriptedActivityComponent.h"
#include "SimplePhysicsComponent.h"
#include "Zone.h"
#include "dZoneManager.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

namespace {
	float Float(const uint32_t bits) { return std::bit_cast<float>(bits); }

	std::string Bits(RakNet::BitStream& stream) {
		std::string bits;
		stream.ResetReadPointer();
		bool bit{};
		while (stream.Read(bit)) bits += bit ? '1' : '0';
		return bits;
	}

	// Counts the platform messages its object's script is told of
	class PlatformMessages : public CppScripts::Script {
	public:
		void OnWaypointReached(Entity* self, const uint32_t waypointIndex) override { arrived.push_back(waypointIndex); }
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&PlatformMessages::OnDeparted>();
		}
		void OnDeparted(Entity* self, GameMessages::Departed& msg) { departed.push_back(msg.waypoint); }
		std::vector<uint32_t> arrived;
		std::vector<uint32_t> departed;
	};

	std::string HexBits(const std::string& hex, const uint32_t count) {
		std::string bits;
		for (size_t i = 0; i + 1 < hex.size(); i += 2) {
			const auto byte = std::stoi(hex.substr(i, 2), nullptr, 16);
			for (int b = 7; b >= 0; b--) bits += ((byte >> b) & 1) ? '1' : '0';
		}
		return bits.substr(0, count);
	}
}

class MovingPlatformComponentTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE MovingPlatforms (id INTEGER, platformIsSimpleMover INTEGER, platformMoveX REAL, platformMoveY REAL, platformMoveZ REAL, platformMoveTime REAL, platformStartAtEnd INTEGER, description TEXT);");
		CDClientDatabase::ExecuteDML("INSERT INTO MovingPlatforms VALUES (41, 1, 0.0, -2.5, 0.0, 1.0, 0, 'Counterweights in the caves');");
	}
	void TearDown() override { TearDownDependencies(); }
};

// How the client chooses: no setting means a mover without a registry component, a simple mover
// with one; the settings choose otherwise
TEST_F(MovingPlatformComponentTest, SubcomponentTypeFromLevelConfig) {
	Entity pathOnly(288300744895900100, info);
	EXPECT_EQ(ChooseMoverSubComponentType(-1, pathOnly), eMoverSubComponentType::mover);
	EXPECT_EQ(ChooseMoverSubComponentType(0, pathOnly), eMoverSubComponentType::mover);
	EXPECT_EQ(ChooseMoverSubComponentType(41, pathOnly), eMoverSubComponentType::simpleMover);

	info.settings.Insert<bool>(u"platformIsMover", true);
	Entity mover(288300744895900101, info);
	EXPECT_EQ(ChooseMoverSubComponentType(41, mover), eMoverSubComponentType::mover);

	info.settings.values.clear();
	info.settings.Insert<bool>(u"platformIsMover", false);
	info.settings.Insert<bool>(u"platformIsSimpleMover", true);
	Entity simple(288300744895900102, info);
	EXPECT_EQ(ChooseMoverSubComponentType(-1, simple), eMoverSubComponentType::simpleMover);

	info.settings.values.clear();
	info.settings.Insert<bool>(u"platformIsMover", false);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	Entity rotater(288300744895900105, info);
	EXPECT_EQ(ChooseMoverSubComponentType(0, rotater), eMoverSubComponentType::rotater);

	// Set, but all false: the client makes no subcomponent
	info.settings.values.clear();
	info.settings.Insert<bool>(u"platformIsMover", false);
	Entity none(288300744895900106, info);
	EXPECT_EQ(ChooseMoverSubComponentType(41, none), eMoverSubComponentType::none);

	// All false with rotate_while_idle: a rotater when it is true, else a mover; without the type settings it does
	// nothing
	info.settings.Insert<bool>(u"rotate_while_idle", true);
	Entity idleRotater(288300744895900107, info);
	EXPECT_EQ(ChooseMoverSubComponentType(41, idleRotater), eMoverSubComponentType::rotater);
	info.settings.values.clear();
	info.settings.Insert<bool>(u"platformIsRotater", false);
	info.settings.Insert<bool>(u"rotate_while_idle", false);
	Entity idleMover(288300744895900108, info);
	EXPECT_EQ(ChooseMoverSubComponentType(41, idleMover), eMoverSubComponentType::mover);
	info.settings.values.clear();
	info.settings.Insert<bool>(u"rotate_while_idle", true);
	Entity idleOnly(288300744895900111, info);
	EXPECT_EQ(ChooseMoverSubComponentType(41, idleOnly), eMoverSubComponentType::simpleMover);
	info.settings.values.clear();
}

// The client makes one subcomponent per setting that is true, mover, simple mover, rotater
TEST_F(MovingPlatformComponentTest, OneSubcomponentPerSetting) {
	info.settings.Insert<bool>(u"platformIsRotater", true);
	info.settings.Insert<bool>(u"platformIsMover", true);
	Entity both(288300744895900107, info);
	const std::vector expected{ eMoverSubComponentType::mover, eMoverSubComponentType::rotater };
	EXPECT_EQ(ChooseSubComponentTypes(-1, both), expected);
	EXPECT_EQ(ChooseMoverSubComponentType(-1, both), eMoverSubComponentType::mover);
	info.settings.values.clear();
}

// The client starts as a mover: a setting that is not there leaves the mover on, so a lone platformIsSimpleMover or
// platformIsRotater adds to it. Any type counts, on when its number is not 0.
TEST_F(MovingPlatformComponentTest, MissingSettingsKeepTheClientsDefaults) {
	info.settings.Insert<bool>(u"platformIsSimpleMover", true);
	Entity simple(288300744895900120, info);
	const std::vector moverAndSimple{ eMoverSubComponentType::mover, eMoverSubComponentType::simpleMover };
	EXPECT_EQ(ChooseSubComponentTypes(41, simple), moverAndSimple);
	info.settings.values.clear();

	info.settings.Insert<bool>(u"platformIsRotater", true);
	Entity rotater(288300744895900121, info);
	const std::vector moverAndRotater{ eMoverSubComponentType::mover, eMoverSubComponentType::rotater };
	EXPECT_EQ(ChooseSubComponentTypes(-1, rotater), moverAndRotater);
	info.settings.values.clear();

	info.settings.Insert<int32_t>(u"platformIsMover", 0);
	info.settings.Insert<int32_t>(u"platformIsSimpleMover", 1);
	Entity numbers(288300744895900122, info);
	const std::vector simpleOnly{ eMoverSubComponentType::simpleMover };
	EXPECT_EQ(ChooseSubComponentTypes(-1, numbers), simpleOnly);
	info.settings.values.clear();
}

// Live: 1 (subcomponents), 1 (dirty), 0 (no path), 1, type 5, the starting point (the object's position and
// rotation, w first), state 9 (waiting at its desired waypoint), waypoint 0, not reversing, then the ending 0 bit
TEST_F(MovingPlatformComponentTest, SimpleMoverConstructionMatchesLive) {
	info.lot = 16141;
	info.pos = NiPoint3(Float(0xc2e02255), Float(0x436d1992), Float(0xc32347e8));
	info.rot = NiQuaternion(Float(0x3f6fa199), 0.0f, Float(0x3eb42497), 0.0f);
	Entity counterweight(288300744895900103, info);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	ASSERT_EQ(platform->GetMoverSubComponentType(), eMoverSubComponentType::simpleMover);
	EXPECT_EQ(platform->GetSimpleMoverSubComponent()->mMove, NiPoint3(0.0f, -2.5f, 0.0f));
	EXPECT_FLOAT_EQ(platform->GetSimpleMoverSubComponent()->mMoveTime, 1.0f);

	RakNet::BitStream stream;
	platform->Serialize(stream, true);
	EXPECT_EQ(Bits(stream), HexBits("d05000000d548b830a4865b50fa11c8f0e6685bcfc000000025c92d0f800000002120000000000000000", 329));

	// Nothing changed: a serialization says so in two bits
	RakNet::BitStream idle;
	platform->Serialize(idle, false);
	EXPECT_EQ(Bits(idle), "00");
}

// The client reads a simple mover's own settings first and its MovingPlatforms row after, so the row's platformMove
// and platformMoveTime win unless the object sets dbonly false; db only, its own are not read at all. Without a row
// dbonly means nothing and its own always count.
TEST_F(MovingPlatformComponentTest, SimpleMoverSettingsInTheClientsOrder) {
	info.lot = 16141;
	const auto move = [this](const int32_t componentID, const LWOOBJID id) {
		Entity entity(id, info);
		auto* const platform = entity.AddComponent<MovingPlatformComponent>(componentID, "");
		const auto* const simpleMover = platform->GetSimpleMoverSubComponent();
		return simpleMover ? std::pair(simpleMover->mMove.y, simpleMover->mMoveTime) : std::pair(-1000.0f, -1000.0f);
	};
	info.settings.Insert<float>(u"platformMoveY", 5.0f);
	info.settings.Insert<float>(u"platformMoveTime", 3.0f);
	EXPECT_EQ(move(41, 288300744895900126), std::pair(-2.5f, 1.0f));
	info.settings.Insert<bool>(u"dbonly", false);
	EXPECT_EQ(move(41, 288300744895900127), std::pair(5.0f, 3.0f));
	info.settings.values.clear();
	info.settings.Insert<float>(u"platformMoveY", 5.0f);
	info.settings.Insert<float>(u"platformMoveTime", 3.0f);
	info.settings.Insert<bool>(u"dbonly", true);
	EXPECT_EQ(move(41, 288300744895900128), std::pair(-2.5f, 1.0f));
	// No row: a simple mover by its setting
	info.settings.Insert<bool>(u"platformIsSimpleMover", true);
	EXPECT_EQ(move(-1, 288300744895900129), std::pair(5.0f, 3.0f));
	info.settings.values.clear();
}

// Live answered every RequestPlatformResync. A NJ counterweight (the one constructed above) got: state 9, not
// reversing, no desired waypoint, waypoints 0 and 1, percent 0, no times, its start position and its start rotation.
// A mover without a path got: state 9, waypoints 0 and 0, no position and no rotation.
TEST_F(MovingPlatformComponentTest, ResyncAnswersLikeLive) {
	info.lot = 16141;
	info.pos = NiPoint3(Float(0xc2e02255), Float(0x436d1992), Float(0xc32347e8));
	info.rot = NiQuaternion(Float(0x3f6fa199), 0.0f, Float(0x3eb42497), 0.0f);
	Entity counterweight(288300744895900123, info);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	GameMessages::PlatformResync resync;
	ASSERT_TRUE(platform->FillResync(resync));
	EXPECT_EQ(static_cast<uint32_t>(resync.eState), 9u);
	EXPECT_FALSE(resync.bReverse);
	EXPECT_FALSE(resync.bStopAtDesiredWaypoint);
	EXPECT_EQ(resync.iDesiredWaypointIndex, -1);
	EXPECT_EQ(resync.iIndex, 0);
	EXPECT_EQ(resync.iNextIndex, 1);
	EXPECT_EQ(resync.fPercentBetweenPoints, 0.0f);
	EXPECT_EQ(resync.fIdleTimeElapsed, 0.0f);
	EXPECT_EQ(resync.fMoveTimeElapsed, 0.0f);
	EXPECT_EQ(resync.ptUnexpectedLocation, info.pos);
	EXPECT_EQ(resync.qUnexpectedRotation, info.rot);

	// On its way: travelling from 0 to 1, where it is
	platform->Run(0.11f);
	platform->Run(0.5f);
	GameMessages::PlatformResync travelling;
	ASSERT_TRUE(platform->FillResync(travelling));
	EXPECT_EQ(static_cast<uint32_t>(travelling.eState), 2u);
	EXPECT_EQ(travelling.iIndex, 0);
	EXPECT_EQ(travelling.iNextIndex, 1);
	// 8 physics steps of 1/15 s since it left
	EXPECT_NEAR(travelling.fPercentBetweenPoints, 8.0f / 15.0f, 0.001f);
	EXPECT_NEAR(travelling.ptUnexpectedLocation.y, info.pos.y - 2.5f * 8.0f / 15.0f, 0.001f);

	info.lot = 2349;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	Entity pathless(288300744895900124, info);
	auto* const mover = pathless.AddComponent<MovingPlatformComponent>(-1, "");
	GameMessages::PlatformResync none;
	ASSERT_TRUE(mover->FillResync(none));
	EXPECT_EQ(static_cast<uint32_t>(none.eState), 9u);
	EXPECT_EQ(none.iDesiredWaypointIndex, -1);
	EXPECT_EQ(none.iIndex, 0);
	EXPECT_EQ(none.iNextIndex, 0);
	EXPECT_EQ(none.ptUnexpectedLocation, NiPoint3(0.0f, 0.0f, 0.0f));
	EXPECT_EQ(none.qUnexpectedRotation, QuatUtils::IDENTITY);
	info.rot = QuatUtils::IDENTITY;
}

// Any player may ask where a platform is, and the answer goes only to the client that asked; a platform's own server
// side sends (no client address) ask no one, and an object without a platform answers nothing
TEST_F(MovingPlatformComponentTest, ResyncRequestIsAnsweredToTheAskingClientOnly) {
	using namespace GameMessageTestUtils;
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	Entity counterweight(288300744895900140, info);
	counterweight.AddComponent<MovingPlatformComponent>(41, "");
	Entity plain(288300744895900141, info);

	GameMessages::RequestPlatformResync request;
	request.target = counterweight.GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::RequestPlatformResync> event(request);
	event.sysAddr = ClientAddress();
	auto packets = Capture([&] { EXPECT_TRUE(counterweight.HandleMsg(event)); });
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_EQ(packets[0].sysAddr, ClientAddress());
	EXPECT_FALSE(packets[0].broadcast);
	const auto answers = SentGameMessages<GameMessages::PlatformResync>(packets);
	ASSERT_EQ(answers.size(), 1u);
	EXPECT_EQ(answers[0].target, counterweight.GetObjectID());

	// the same through the dispatcher's wrapper, from the asking client's address
	GameMessages::Received<GameMessages::RequestPlatformResync> received;
	received.target = counterweight.GetObjectID();
	packets = Capture([&] { received.Handle(counterweight, ClientAddress()); });
	EXPECT_EQ(packets.size(), 1u);

	// a server-internal send has no one to answer
	GameMessages::NetGameMsgEvent<GameMessages::RequestPlatformResync> internal(request);
	packets = Capture([&] { EXPECT_FALSE(counterweight.HandleMsg(internal)); });
	EXPECT_TRUE(packets.empty());

	// no platform on the object
	GameMessages::NetGameMsgEvent<GameMessages::RequestPlatformResync> noPlatform(request);
	noPlatform.sysAddr = ClientAddress();
	packets = Capture([&] { EXPECT_FALSE(plain.HandleMsg(noPlatform)); });
	EXPECT_TRUE(packets.empty());
}

// A simple mover is a platform on its own two waypoint path, run once. Sent to its end it waits the shortest wait at
// waypoint 0 (9), serializes travelling from it (2), and after platformMoveTime it has arrived: stopped at its final
// waypoint 1 (28), moved by platformMove, and turned round
TEST_F(MovingPlatformComponentTest, SimpleMoverTripTiming) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	Entity counterweight(288300744895900104, info);
	counterweight.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	auto* const mover = platform->GetSimpleMoverSubComponent();
	ASSERT_NE(mover->mPath, nullptr);
	ASSERT_EQ(mover->mPath->pathWaypoints.size(), 2u);
	EXPECT_EQ(mover->mPath->pathBehavior, PathBehavior::Once);
	EXPECT_EQ(mover->mPath->pathWaypoints[1].position, NiPoint3(10.0f, 17.5f, 30.0f));
	EXPECT_FLOAT_EQ(mover->mPath->pathWaypoints[0].speed, 2.5f);

	platform->GotoWaypoint(1);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 1);
	RakNet::BitStream waiting;
	platform->Serialize(waiting, false);
	// 1, not dirty, 1, type 5, no starting point, the state: waiting at 0 forwards, then the ending 0
	EXPECT_EQ(Bits(waiting), "101" "00000101000000000000000000000000" "0" "1" "00001001000000000000000000000000" "00000000000000000000000000000000" "0" "0");

	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, ePlatformStateFlag::Travelling);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_FALSE(mover->mInReverse);
	RakNet::BitStream sent;
	platform->Serialize(sent, false);
	EXPECT_EQ(Bits(sent), "101" "00000101000000000000000000000000" "0" "1" "00000010000000000000000000000000" "00000000000000000000000000000000" "0" "0");

	platform->Run(0.5f);
	EXPECT_EQ(mover->mState, ePlatformStateFlag::Travelling);
	// 8 physics steps of 1/15 s since it left
	EXPECT_NEAR(counterweight.GetPosition().y, 20.0f - 2.5f * 8.0f / 15.0f, 0.001f);
	EXPECT_NEAR(mover->mPercentBetweenPoints, 8.0f / 15.0f, 0.001f);
	platform->Run(0.6f);
	EXPECT_EQ(mover->mState, ePlatformStateFlag::Stopped | ePlatformStateFlag::ReachedDesiredWaypoint | ePlatformStateFlag::ReachedFinalDestination);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mNextWaypointIndex, 0u);
	EXPECT_TRUE(mover->mInReverse);
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 17.5f, 30.0f));
	// Stopped there it was not serialized: each client's arrives by itself
	RakNet::BitStream arrived;
	platform->Serialize(arrived, false);
	EXPECT_EQ(Bits(arrived), "00");

	// And back: it waits at its end (25), reversed
	platform->GotoWaypoint(0);
	EXPECT_EQ(mover->mState, 25u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_TRUE(mover->mInReverse);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_FALSE(mover->mInReverse);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 20.0f, 30.0f));
}

// The client's simple mover only turns at a waypoint. Sent back while on its way it goes on to the end it was heading
// for, stops there, and then sets off for the waypoint it was sent to. Stopped on its way it stops at that end.
TEST_F(MovingPlatformComponentTest, SimpleMoverOnlyTurnsAtAWaypoint) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	Entity counterweight(288300744895900120, info);
	info.settings.values.clear();
	counterweight.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	auto* const mover = platform->GetSimpleMoverSubComponent();
	EXPECT_EQ(mover->mState, 12u);

	platform->GotoWaypoint(1);
	platform->Run(0.11f);
	platform->Run(0.4f);
	EXPECT_EQ(mover->mState, 2u);
	platform->GotoWaypoint(0);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_FALSE(mover->mInReverse);
	EXPECT_EQ(mover->mNextWaypointIndex, 1u);
	platform->Run(0.4f);
	EXPECT_NEAR(counterweight.GetPosition().y, 18.0f, 0.001f);
	// At its end it waits to go back
	platform->Run(0.3f);
	EXPECT_EQ(mover->mState, 25u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(0.5f);
	// Stopped on its way: it goes on to the end it was heading for
	platform->StopPathing();
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(0.6f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 20.0f, 30.0f));
	platform->Run(1.0f);
	EXPECT_EQ(mover->mState, 28u);
}

// One that starts at its end (platformStartAtEnd) is there, turned round: the client takes the direction it is
// constructed with, and goes back from there
TEST_F(MovingPlatformComponentTest, SimpleMoverStartsAtItsEnd) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"platformStartAtEnd", true);
	Entity counterweight(288300744895900121, info);
	info.settings.values.clear();
	counterweight.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	auto* const mover = platform->GetSimpleMoverSubComponent();
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mNextWaypointIndex, 0u);
	EXPECT_TRUE(mover->mInReverse);
	platform->Run(0.05f);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 17.5f, 30.0f));
	platform->Run(0.06f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 20.0f, 30.0f));
}

// A rotater's subcomponent is type 6 with a mover's data (the client reads both the same way)
TEST_F(MovingPlatformComponentTest, RotaterIsWrittenAsTypeSix) {
	info.settings.Insert<bool>(u"platformIsMover", false);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	Entity rotater(288300744895900107, info);
	info.settings.values.clear();
	auto* const platform = rotater.AddComponent<MovingPlatformComponent>(-1, "");
	ASSERT_EQ(platform->GetMoverSubComponentType(), eMoverSubComponentType::rotater);
	ASSERT_NE(platform->GetMoverSubComponent(), nullptr);
	platform->SetSerialized(true);
	// Without a path it does not run: it stays stopped at its waypoint, also when started
	EXPECT_EQ(platform->GetMoverSubComponent()->mState, 12u);
	platform->StartPathing();
	EXPECT_EQ(platform->GetMoverSubComponent()->mState, 12u);

	RakNet::BitStream stream;
	platform->Serialize(stream, true);
	const auto bits = Bits(stream);
	// 1 (subcomponents), 1 (path written with the construction), 0 (no path), 1 (one follows), type 6
	EXPECT_EQ(bits.substr(0, 4 + 32), "1101" "00000110000000000000000000000000");
	EXPECT_EQ(bits.back(), '0');
}

// A mover runs on the server as live ran it: it waits at its first waypoint (9: waiting at a waypoint, as the GF
// shooting gallery targets were constructed), travels after the waypoint's wait (2), waits at the other end (25, turned
// round on a bounce path); sent to a waypoint to stop it waits with the desired waypoint, leaves and stops there (28)
TEST_F(MovingPlatformComponentTest, MoverRunsLikeLive) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestMoverPath";
	path.pathBehavior = PathBehavior::Bounce;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f;
	first.movingPlatform.wait = 2.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	second.movingPlatform.wait = 1.0f;
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	Entity entity(288300744895900108, info);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestMoverPath");
	ASSERT_TRUE(platform->IsMover());
	auto* const mover = platform->GetMoverSubComponent();
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mNextWaypointIndex, 1u);

	platform->Run(1.9f);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_FLOAT_EQ(mover->mIdleTimeElapsed, 1.9f);
	platform->Run(0.2f);
	EXPECT_EQ(mover->mState, 2u);

	// 5 units a second over 10
	platform->Run(1.0f);
	EXPECT_NEAR(mover->mPercentBetweenPoints, 0.5f, 0.001f);
	EXPECT_NEAR(mover->mPosition.x, 5.0f, 0.01f);
	GameMessages::PlatformResync resync;
	platform->FillResync(resync);
	EXPECT_EQ(static_cast<uint32_t>(resync.eState), 2u);
	EXPECT_EQ(resync.iIndex, 0);
	EXPECT_EQ(resync.iNextIndex, 1);
	EXPECT_NEAR(resync.fPercentBetweenPoints, 0.5f, 0.001f);

	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 25u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mNextWaypointIndex, 0u);
	EXPECT_TRUE(mover->mInReverse);
	EXPECT_EQ(mover->mPercentBetweenPoints, 0.0f);

	// Sent back to the start to stop there: it waits out the waypoint's wait, leaves and stays
	platform->GotoWaypoint(0, true);
	EXPECT_EQ(mover->mState, 25u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	EXPECT_TRUE(mover->mShouldStopAtDesiredWaypoint);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	platform->Run(2.5f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);
	platform->Run(10.0f);
	EXPECT_EQ(mover->mState, 28u);

	// Started at a waypoint it first waits there (issue 964), then stopped mid way (4, the bit the client stops on) and
	// started again
	platform->StartPathing();
	EXPECT_EQ(mover->mState, 25u);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(1.0f);
	platform->StopPathing();
	EXPECT_EQ(mover->mState, 4u);
	const auto percent = mover->mPercentBetweenPoints;
	platform->Run(1.0f);
	EXPECT_EQ(mover->mPercentBetweenPoints, percent);
	platform->StartPathing();
	EXPECT_EQ(mover->mState, 2u);
}

// The NJ falling tiles in the live captures (LOT 14335, a two waypoint path run once, not started on load): 12 until
// stepped on, sent to waypoint 1 it waits (9) and leaves (2); there it has stopped and turned round (28), and sent back
// it waits (25, reversed, towards 0) and leaves (2), to stop at the start as live constructed used tiles (28, forwards)
TEST_F(MovingPlatformComponentTest, MoverOnceLikeLiveFallingTile) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestDropPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 10.0f, 0.0f);
	first.speed = 5.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(0.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	Entity entity(288300744895900109, info);
	info.settings.values.clear();
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestDropPath");
	auto* const mover = platform->GetMoverSubComponent();
	EXPECT_EQ(mover->mState, 12u);
	platform->Run(5.0f);
	EXPECT_EQ(mover->mState, 12u);

	platform->GotoWaypoint(1);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 1);
	EXPECT_TRUE(mover->mShouldStopAtDesiredWaypoint);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(1.0f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mNextWaypointIndex, 0u);
	EXPECT_TRUE(mover->mInReverse);
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);

	platform->GotoWaypoint(0);
	EXPECT_EQ(mover->mState, 25u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mNextWaypointIndex, 1u);
	EXPECT_FALSE(mover->mInReverse);
}

// The object goes with its mover on the server (the client's platform moves it ignoring the dirty flags), turned between the
// waypoints' rotations, and its physics are not serialized for it: live sent a moving target's mover data only
TEST_F(MovingPlatformComponentTest, MoverCarriesItsObject) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestCarryPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	second.rotation = NiQuaternion(0.0f, 0.0f, 1.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	Entity entity(288300744895900110, info);
	auto* const simplePhysics = entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestCarryPath");

	RakNet::BitStream before;
	simplePhysics->Serialize(before, false);
	platform->Run(0.11f);
	platform->Run(1.0f);
	EXPECT_NEAR(entity.GetPosition().x, 5.0f, 0.01f);
	EXPECT_NEAR(std::abs(entity.GetRotation().y), 0.7071f, 0.001f);

	RakNet::BitStream moved;
	simplePhysics->Serialize(moved, false);
	// No position and rotation (seven floats) in it
	EXPECT_LT(moved.GetNumberOfBitsUsed(), 7u * 32u);

	platform->Run(1.1f);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f));
	EXPECT_NEAR(std::abs(entity.GetRotation().y), 1.0f, 0.001f);
}

// SetCurrentPath (live's shooting gallery script puts its moving platform targets on their paths with it): the mover
// starts over at the path's waypoint, waiting there as live constructed the targets (9), and the path is written once
TEST_F(MovingPlatformComponentTest, SetCurrentPathPutsTheMoverOnThePath) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestTargetPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(1.0f, 2.0f, 3.0f);
	first.speed = 10.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(1.0f, 2.0f, 23.0f);
	PathWaypoint third = first;
	third.position = NiPoint3(1.0f, 2.0f, 43.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	Entity entity(288300744895900111, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(0, "");
	ASSERT_EQ(platform->GetMoverSubComponentType(), eMoverSubComponentType::mover);
	EXPECT_FALSE(platform->IsMover());
	EXPECT_FALSE(platform->SetCurrentPath("NoSuchPath"));

	ASSERT_TRUE(platform->SetCurrentPath("TestTargetPath", 0));
	ASSERT_TRUE(platform->IsMover());
	auto* const mover = platform->GetMoverSubComponent();
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mNextWaypointIndex, 1u);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(1.0f, 2.0f, 3.0f));

	// 1 (subcomponents), 1 (the path changed), 1 (there is one), its name's length
	RakNet::BitStream withPath;
	platform->Serialize(withPath, false);
	EXPECT_EQ(Bits(withPath).substr(0, 3 + 16), "111" "0000111000000000");
	RakNet::BitStream withoutPath;
	platform->Serialize(withoutPath, false);
	EXPECT_EQ(Bits(withoutPath).substr(0, 2), "10");

	// It leaves after the shortest wait and passes the middle waypoint waiting there (9), as the live targets did
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 2u);
}

// The NJ counterweights in the live captures (LOT 16141, the Frakjaw battle): when the quick build completes the simple
// mover is serialized waiting at waypoint 0 (9), then travelling from it (2); it stops at its end without a
// serialization, where PlatformAtLastWaypoint tells the scripts
TEST_F(MovingPlatformComponentTest, BuiltSimpleMoverSetsOffLikeLive) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	Entity counterweight(288300744895900112, info);
	counterweight.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = counterweight.AddComponent<MovingPlatformComponent>(41, "");
	auto* const mover = platform->GetSimpleMoverSubComponent();
	uint32_t atLastWaypoint = 0;
	platform->AddPlatformAtLastWaypointCallback([&atLastWaypoint] { atLastWaypoint++; });

	platform->OnCompleteQuickBuild();
	RakNet::BitStream built;
	platform->Serialize(built, false);
	EXPECT_EQ(Bits(built), "101" "00000101000000000000000000000000" "0" "1" "00001001000000000000000000000000" "00000000000000000000000000000000" "0" "0");

	counterweight.Update(0.0f); // timers added now start on the next update
	counterweight.Update(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	RakNet::BitStream travelling;
	platform->Serialize(travelling, false);
	EXPECT_EQ(Bits(travelling), "101" "00000101000000000000000000000000" "0" "1" "00000010000000000000000000000000" "00000000000000000000000000000000" "0" "0");

	counterweight.Update(0.0f);
	counterweight.Update(0.5f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_EQ(atLastWaypoint, 0u);
	counterweight.Update(0.6f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(atLastWaypoint, 1u);
	EXPECT_EQ(counterweight.GetPosition(), NiPoint3(10.0f, 17.5f, 30.0f));
	RakNet::BitStream arrived;
	platform->Serialize(arrived, false);
	EXPECT_EQ(Bits(arrived), "00");
}

// The client's rotator: the velocity that turns from no rotation to the configured one in
// half the rate. The client's matrices about an axis turn the other way round than the usual ones, so a quarter turn
// about x in 1 s is -pi/2 about x; in reverse it is the other way. Whole turns have no axis and give no velocity. Half
// a turn can go either way round: the float pi is a little over pi, so the shortest way is the usual direction.
TEST_F(MovingPlatformComponentTest, RotatorAngularVelocityAsTheClient) {
	constexpr float pi = 3.14159265358979323846f;
	const auto quarterX = CalcRotatorAngularVelocity(0.5f * pi, 0.0f, 0.0f, 2.0f, false);
	EXPECT_NEAR(quarterX.x, -pi / 2.0f, 0.0001f);
	EXPECT_NEAR(quarterX.y, 0.0f, 0.0001f);
	EXPECT_NEAR(quarterX.z, 0.0f, 0.0001f);
	const auto quarterXReverse = CalcRotatorAngularVelocity(0.5f * pi, 0.0f, 0.0f, 2.0f, true);
	EXPECT_NEAR(quarterXReverse.x, pi / 2.0f, 0.0001f);

	const auto eighthY = CalcRotatorAngularVelocity(0.0f, 0.25f * pi, 0.0f, 4.0f, false);
	EXPECT_NEAR(eighthY.y, -pi / 8.0f, 0.0001f);
	const auto quarterZ = CalcRotatorAngularVelocity(0.0f, 0.0f, 0.5f * pi, 1.0f, false);
	EXPECT_NEAR(quarterZ.z, -pi, 0.0001f);

	// x * (y * z): a quarter turn about x and one about y is a third of a turn about (-1, -1, 1)
	const auto both = CalcRotatorAngularVelocity(0.5f * pi, 0.5f * pi, 0.0f, 2.0f, false);
	const float third = 2.0f * pi / 3.0f / std::sqrt(3.0f);
	EXPECT_NEAR(both.x, -third, 0.0001f);
	EXPECT_NEAR(both.y, -third, 0.0001f);
	EXPECT_NEAR(both.z, third, 0.0001f);

	EXPECT_EQ(CalcRotatorAngularVelocity(2.0f * pi, 0.0f, 0.0f, 2.0f, false), NiPoint3Constant::ZERO);
	EXPECT_EQ(CalcRotatorAngularVelocity(0.0f, 0.0f, 0.0f, 2.0f, false), NiPoint3Constant::ZERO);
	EXPECT_EQ(CalcRotatorAngularVelocity(0.5f * pi, 0.0f, 0.0f, 0.0f, false), NiPoint3Constant::ZERO);

	const auto halfX = CalcRotatorAngularVelocity(pi, 0.0f, 0.0f, 2.0f, false);
	EXPECT_NEAR(halfX.x, pi, 0.0001f);
}

// A rotator on a path stays at its waypoint and turns its object at its angular velocity while it travels (rotY half a
// half turn at rate 2: a quarter turn the client's way about y each second), without a serialization of its physics;
// stopped it turns no more, started again it does
TEST_F(MovingPlatformComponentTest, RotatorTurnsItsObject) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestRotatorPath";
	path.pathBehavior = PathBehavior::Loop;
	PathWaypoint first;
	first.position = NiPoint3(1.0f, 2.0f, 3.0f);
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 2.0f, 3.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(1.0f, 2.0f, 3.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"platformIsMover", false);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	info.settings.Insert<float>(u"rotY", 0.5f);
	info.settings.Insert<float>(u"rate", 2.0f);
	Entity entity(288300744895900113, info);
	info.settings.values.clear();
	auto* const simplePhysics = entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestRotatorPath");
	ASSERT_EQ(platform->GetMoverSubComponentType(), eMoverSubComponentType::rotater);
	auto* const rotator = platform->GetMoverSubComponent();
	EXPECT_EQ(rotator->mState, 2u);

	RakNet::BitStream before;
	simplePhysics->Serialize(before, false);
	platform->Run(1.0f);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_NEAR(entity.GetRotation().w, 0.7071f, 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, -0.7071f, 0.001f);
	RakNet::BitStream moved;
	simplePhysics->Serialize(moved, false);
	EXPECT_LT(moved.GetNumberOfBitsUsed(), 7u * 32u);

	platform->StopPathing();
	EXPECT_EQ(rotator->mState & 7u, 4u);
	platform->Run(1.0f);
	EXPECT_NEAR(entity.GetRotation().y, -0.7071f, 0.001f);

	platform->StartPathing();
	EXPECT_EQ(rotator->mState, 2u);
	platform->Run(1.0f);
	EXPECT_NEAR(std::abs(entity.GetRotation().y), 1.0f, 0.001f);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(1.0f, 2.0f, 3.0f));
}

// A rotator sent to a waypoint never gets there: one ahead sends it forwards, one behind backwards, as the client's
// rotator is sent either way. Sent the way it turns it (again) travels; sent the other way it turns round and its
// object, put in the waypoint's rotation as a resynced client's is, turns the other way.
TEST_F(MovingPlatformComponentTest, RotatorSentToAWaypointTurnsThatWay) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestRotatorWaypointPath";
	path.pathBehavior = PathBehavior::Loop;
	PathWaypoint first;
	first.position = NiPoint3(1.0f, 2.0f, 3.0f);
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 2.0f, 3.0f);
	PathWaypoint third = first;
	third.position = NiPoint3(20.0f, 2.0f, 3.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(10.0f, 2.0f, 3.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"platformIsMover", false);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	info.settings.Insert<float>(u"rotY", 0.5f);
	info.settings.Insert<float>(u"rate", 2.0f);
	info.settings.Insert<int32_t>(u"attached_path_start", 1);
	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	Entity entity(288300744895900125, info);
	info.settings.values.clear();
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestRotatorWaypointPath");
	auto* const rotator = platform->GetSubComponent(eMoverSubComponentType::rotater);
	ASSERT_NE(rotator, nullptr);
	EXPECT_EQ(rotator->mState, 12u);
	EXPECT_EQ(rotator->mCurrentWaypointIndex, 1u);
	platform->Run(1.0f);
	EXPECT_EQ(entity.GetRotation(), QuatUtils::IDENTITY);

	// Forwards, the way it is set: it travels and turns
	platform->GotoWaypoint(2);
	EXPECT_EQ(rotator->mState, 2u);
	EXPECT_FALSE(rotator->mInReverse);
	EXPECT_EQ(rotator->mDesiredWaypointIndex, 2);
	platform->Run(1.0f);
	EXPECT_NEAR(entity.GetRotation().w, 0.7071f, 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, -0.7071f, 0.001f);
	EXPECT_EQ(rotator->mCurrentWaypointIndex, 1u);

	// Backwards: it turns round, from the waypoint's rotation
	platform->GotoWaypoint(0);
	EXPECT_EQ(rotator->mState & 7u, 2u);
	EXPECT_TRUE(rotator->mInReverse);
	EXPECT_EQ(entity.GetRotation(), QuatUtils::IDENTITY);
	GameMessages::PlatformResync resync;
	ASSERT_TRUE(platform->FillResync(resync));
	EXPECT_TRUE(resync.bReverse);
	EXPECT_EQ(resync.iIndex, 1);
	platform->Run(1.0f);
	EXPECT_NEAR(entity.GetRotation().w, 0.7071f, 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, 0.7071f, 0.001f);

	// Stopped, and sent backwards again: it travels on the way it was
	platform->StopPathing();
	EXPECT_EQ(rotator->mState & 7u, 4u);
	platform->GotoWaypoint(0);
	EXPECT_EQ(rotator->mState, 2u);
	EXPECT_TRUE(rotator->mInReverse);
	platform->Run(1.0f);
	EXPECT_NEAR(std::abs(entity.GetRotation().y), 1.0f, 0.001f);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(10.0f, 2.0f, 3.0f));
}

// An object with both a mover and a rotator (platformIsMover and platformIsRotater): the client makes both and runs
// both. The mover carries the object along the path while the rotator turns it; where the mover arrives the object is
// put in the waypoint's rotation, and the rotator turns it on from there.
TEST_F(MovingPlatformComponentTest, MoverAndRotatorBothRun) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestMoverRotatorPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"platformIsMover", true);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	info.settings.Insert<float>(u"rotY", 0.5f);
	info.settings.Insert<float>(u"rate", 2.0f);
	Entity entity(288300744895900122, info);
	info.settings.values.clear();
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestMoverRotatorPath");
	auto* const mover = platform->GetSubComponent(eMoverSubComponentType::mover);
	auto* const rotator = platform->GetSubComponent(eMoverSubComponentType::rotater);
	ASSERT_NE(mover, nullptr);
	ASSERT_NE(rotator, nullptr);
	EXPECT_TRUE(platform->IsMover());
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(rotator->mState, 2u);

	// Both are written: the path, then type 4 and type 6 with a platform's data each
	RakNet::BitStream stream;
	platform->Serialize(stream, true);
	const auto bits = Bits(stream);
	const std::string moverType = "1" "00000100000000000000000000000000";
	const std::string rotatorType = "1" "00000110000000000000000000000000";
	const auto moverAt = bits.find(moverType);
	ASSERT_NE(moverAt, std::string::npos);
	EXPECT_NE(bits.find(rotatorType, moverAt + moverType.size()), std::string::npos);

	// The mover waits its 0.1 s; the rotator turns from the start: a quarter turn a second
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	platform->Run(0.89f);
	EXPECT_NEAR(entity.GetPosition().x, 5.0f * 14.0f / 15.0f, 0.001f); // 14 physics steps since it left
	EXPECT_NEAR(entity.GetRotation().w, 0.7071f, 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, -0.7071f, 0.001f);

	// At the end of the path the mover stops and the object is in the waypoint's rotation; the rotator goes on from it
	platform->Run(1.2f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(rotator->mState, 2u);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f));
	const float angle = 1.2f * 3.14159265f / 2.0f;
	EXPECT_NEAR(entity.GetRotation().w, std::cos(angle / 2.0f), 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, -std::sin(angle / 2.0f), 0.001f);
	platform->Run(1.0f);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f));

	// Stopped, neither goes on
	platform->StopPathing();
	EXPECT_EQ(rotator->mState & 7u, 4u);
	const auto rotation = entity.GetRotation();
	platform->Run(1.0f);
	EXPECT_EQ(entity.GetRotation(), rotation);
}

// Live's movers at a waypoint between the ends of their path: the object is put at the waypoint and serialized waiting
// there (9), keeps the velocity it came with for the wait (the client only takes it away at
// an end or when stopped), and is serialized leaving (2) from where that took it, with the part of the next stretch it
// is from the waypoint: the GF shooting gallery subs (speed 15, no wait, so the shortest, 0.1 s: two of live's frames)
// left 2 units past each waypoint. From there it goes the next stretch's direction and arrives as it passes the
// waypoint. At the end of the path it stops where the waypoint is.
TEST_F(MovingPlatformComponentTest, MoverKeepsItsVelocityThroughAWaitLikeLive) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestCornerPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 15.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(30.0f, 0.0f, 0.0f);
	PathWaypoint third = first;
	third.position = NiPoint3(30.0f, 0.0f, 30.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	Entity entity(288300744895900114, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestCornerPath");
	auto* const mover = platform->GetMoverSubComponent();
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_EQ(mover->mPercentBetweenPoints, 0.0f);

	platform->Run(2.0f);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mPosition, NiPoint3(30.0f, 0.0f, 0.0f));
	EXPECT_EQ(mover->mPercentBetweenPoints, 0.0f);

	platform->Run(1.0f / 15.0f);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_NEAR(mover->mPosition.x, 31.0f, 0.001f);
	platform->Run(1.0f / 15.0f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_NEAR(mover->mPosition.x, 32.0f, 0.001f);
	EXPECT_NEAR(mover->mPosition.z, 0.0f, 0.001f);
	EXPECT_NEAR(mover->mPercentBetweenPoints, 2.0f / 30.0f, 0.001f);
	EXPECT_NEAR(entity.GetPosition().x, 32.0f, 0.001f);

	platform->Run(1.0f);
	EXPECT_NEAR(mover->mPosition.x, 32.0f, 0.001f);
	EXPECT_NEAR(mover->mPosition.z, 15.0f, 0.001f);
	platform->Run(1.0f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 2u);
	EXPECT_EQ(mover->mPosition, NiPoint3(30.0f, 0.0f, 30.0f));
	platform->Run(1.0f);
	EXPECT_EQ(mover->mPosition, NiPoint3(30.0f, 0.0f, 30.0f));
	EXPECT_EQ(entity.GetPosition(), NiPoint3(30.0f, 0.0f, 30.0f));
}

// Live moved platforms in fixed physics steps of 1/15 s while its loop ran faster or slower: on a 60 a second loop
// the platform moves every fourth frame, a whole step at a time, and the waypoint wait counts the loop's frames, so it
// leaves a waypoint (after the 0.1 s wait) a whole number of steps past it: 2 here, as live's subs at speed 15 (2.0)
TEST_F(MovingPlatformComponentTest, MoverMovesInLivesPhysicsSteps) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestStepPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 15.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(3.0f, 0.0f, 0.0f);
	PathWaypoint third = first;
	third.position = NiPoint3(3.0f, 0.0f, 30.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	Entity entity(288300744895900130, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestStepPath");
	auto* const mover = platform->GetMoverSubComponent();
	constexpr float frame = 1.0f / 60.0f;
	int frames = 0;
	while (mover->mState != 2u && frames < 60) { platform->Run(frame); frames++; }
	ASSERT_EQ(mover->mState, 2u);

	// Travelling: the object moves only on the frames a step falls in, by speed / 15
	std::vector<float> xs;
	for (int i = 0; i < 8; i++) {
		platform->Run(frame);
		xs.push_back(mover->mPosition.x);
	}
	int moves = 0;
	for (size_t i = 1; i < xs.size(); i++) {
		if (xs[i] == xs[i - 1]) continue;
		moves++;
		EXPECT_NEAR(xs[i] - xs[i - 1], 1.0f, 0.001f);
	}
	EXPECT_EQ(moves, 2);

	// At waypoint 1 (3 units on): waiting, then off the next stretch's way from a whole number of steps past it
	frames = 0;
	while (!(mover->mState == 2u && mover->mCurrentWaypointIndex == 1u) && frames < 120) { platform->Run(frame); frames++; }
	ASSERT_EQ(mover->mCurrentWaypointIndex, 1u);
	ASSERT_EQ(mover->mState, 2u);
	const float drift = mover->mPosition.x - 3.0f;
	const float steps = drift / 1.0f;
	EXPECT_NEAR(steps, std::round(steps), 0.001f);
	EXPECT_GE(std::round(steps), 1.0f);
	EXPECT_LE(std::round(steps), 3.0f);
}

// A simple mover without a quick build runs from when it is loaded, as a mover does: waiting at its waypoint (9) for the
// shortest wait, then off to its other end, where it has stopped (28). With startPathingOnLoad false it stays as it was
// made (12), and so does one its script stops when it starts up (live's NJ spinner script, L_NJ_SPINNER_SERVER).
// The client starts an object's scripts before its platforms move: a long first frame (a zone's first spawns) must not
// carry a spinner off its first waypoint before its script's startup stops it there (the Fire Temple entrance
// elevator spinners stood at the wrong end, and a player who used one stayed frozen as it never arrived)
TEST_F(MovingPlatformComponentTest, PlatformWaitsForItsScriptStartup) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	for (const bool startAtEnd : { false, true }) {
		info.settings.Insert<bool>(u"platformStartAtEnd", startAtEnd);
		Entity spinner(startAtEnd ? 288300744895900131 : 288300744895900130, info);
		info.settings.values.clear();
		spinner.AddComponent<SimplePhysicsComponent>(-1);
		auto* const platform = spinner.AddComponent<MovingPlatformComponent>(41, "");
		auto* const mover = platform->GetSimpleMoverSubComponent();
		const uint32_t start = startAtEnd ? 1 : 0;
		spinner.ScheduleScriptStartup();
		EXPECT_TRUE(spinner.IsScriptStartupPending());

		// The frame it was made in took a second: it is still waiting at its waypoint
		spinner.Update(1.0f);
		EXPECT_EQ(mover->mState, 9u);
		EXPECT_EQ(mover->mCurrentWaypointIndex, start);

		// The next frame its script starts up first (the spinners stop their platform there), then the platform runs
		spinner.Update(0.0f);
		EXPECT_FALSE(spinner.IsScriptStartupPending());
		platform->StopPathing();
		EXPECT_EQ(mover->mState, 12u);
		spinner.Update(1.0f);
		spinner.Update(1.0f);
		EXPECT_EQ(mover->mState, 12u);
		EXPECT_EQ(mover->mCurrentWaypointIndex, start);

		// Used, it goes to its other end and arrives there
		platform->GotoWaypoint(1 - start, true);
		for (int i = 0; i < 4; i++) spinner.Update(1.0f);
		EXPECT_EQ(mover->mCurrentWaypointIndex, 1 - start);
		EXPECT_NE(mover->mState & ePlatformStateFlag::ReachedDesiredWaypoint, 0u);
	}
}

TEST_F(MovingPlatformComponentTest, SimpleMoverSetsOffOnLoadUnlessToldNotTo) {
	info.lot = 16141;
	info.pos = NiPoint3(10.0f, 20.0f, 30.0f);
	info.rot = QuatUtils::IDENTITY;
	{
		Entity entity(288300744895900115, info);
		entity.AddComponent<SimplePhysicsComponent>(-1);
		auto* const platform = entity.AddComponent<MovingPlatformComponent>(41, "");
		auto* const mover = platform->GetSimpleMoverSubComponent();
		EXPECT_EQ(mover->mState, 9u);
		entity.Update(0.05f);
		EXPECT_EQ(mover->mState, 9u);
		entity.Update(0.06f);
		EXPECT_EQ(mover->mState, 2u);
		entity.Update(0.0f);
		entity.Update(1.1f);
		EXPECT_EQ(mover->mState, 28u);
		EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
		// Stopped at its end it does not set off again by itself
		entity.Update(1.0f);
		EXPECT_EQ(mover->mState, 28u);
	}
	{
		Entity entity(288300744895900116, info);
		auto* const platform = entity.AddComponent<MovingPlatformComponent>(41, "");
		auto* const mover = platform->GetSimpleMoverSubComponent();
		platform->StopPathing();
		EXPECT_EQ(mover->mState, 12u);
		entity.Update(1.0f);
		EXPECT_EQ(mover->mState, 12u);
		EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	}
	{
		info.settings.Insert<bool>(u"startPathingOnLoad", false);
		Entity entity(288300744895900117, info);
		info.settings.values.clear();
		auto* const platform = entity.AddComponent<MovingPlatformComponent>(41, "");
		auto* const mover = platform->GetSimpleMoverSubComponent();
		EXPECT_EQ(mover->mState, 12u);
		entity.Update(1.0f);
		EXPECT_EQ(mover->mState, 12u);
	}
}

// L_SIMPLE_ONCE_ONLY_MOVER_SPINNER_EVENT: the platform goes to its waypoint 1 when the event named in its
// name_deactivated_event is fired at it, and at no other
TEST_F(MovingPlatformComponentTest, OnceOnlyMoverGoesOnItsSpinnersEvent) {
	info.lot = 16141;
	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	info.settings.Insert<std::u16string>(u"name_deactivated_event", u"blades_off");
	Entity entity(288300744895900118, info);
	info.settings.values.clear();
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(41, "");
	auto* const mover = platform->GetSimpleMoverSubComponent();
	SimpleOnceOnlyMoverSpinnerEvent script;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);

	entity.OnFireEventServerSide(&entity, "blades_on", 0, 0, 0);
	EXPECT_EQ(mover->mState, 12u);
	entity.OnFireEventServerSide(&entity, "blades_off", 0, 0, 0);
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 1);
	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
}

// L_FIRE_TRANS_ROCKS: a rock that arrived at its top (waypoint 1) holds there (the PlatHold timer) and is then sent
// back down to waypoint 0
TEST_F(MovingPlatformComponentTest, FireTransRockGoesBackDownAfterItsHold) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestRockPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(0.0f, 10.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	Entity entity(288300744895900119, info);
	info.settings.values.clear();
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestRockPath");
	auto* const mover = platform->GetMoverSubComponent();
	FireTransRocks script;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	script.OnStartup(&entity);
	EXPECT_EQ(entity.GetVarAsString(u"RockManagerGroup"), "FireTransRocksManager");

	platform->GotoWaypoint(1);
	platform->Run(0.11f);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);

	GameMessages::TimerDone hold;
	hold.name = "PlatHold";
	entity.HandleMsg(hold);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	platform->Run(0.11f);
	platform->Run(2.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
}

// L_EARTH_TRANS_PILLARS: a player getting on sinks the pillar to waypoint 1, where it stops; getting off sends it back
// up. A second player on it keeps it down until both are off, and the 5 s check takes off a player who no longer
// exists (here neither player is in the entity manager).
TEST_F(MovingPlatformComponentTest, EarthTransPillarSinksWithAPlayerOnIt) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestPillarPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint top;
	top.position = NiPoint3(0.0f, 10.0f, 0.0f);
	top.speed = 10.0f;
	PathWaypoint bottom = top;
	bottom.position = NiPoint3(0.0f, 0.0f, 0.0f);
	path.pathWaypoints = { top, bottom };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.settings.Insert<bool>(u"startPathingOnLoad", false);
	Entity pillar(288300744895900120, info);
	info.settings.values.clear();
	Entity player(288300744895900121, info);
	Entity other(288300744895900122, info);
	auto* const platform = pillar.AddComponent<MovingPlatformComponent>(-1, "TestPillarPath");
	auto* const mover = platform->GetMoverSubComponent();
	EarthTransPillars script;
	pillar.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	const auto fire = [&](Entity* sender, const std::u16string& args) {
		GameMessages::FireEventServerSideEvent event;
		event.sender = sender;
		event.msg.args = args;
		ScriptComponent::Forward(pillar, event);
	};

	// Nothing happens until someone is on it
	platform->Run(1.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_NE(mover->mState & ePlatformStateFlag::Stopped, 0u);

	fire(&player, u"PlayerOnPillar");
	fire(&other, u"PlayerOnPillar");
	EXPECT_TRUE(pillar.GetVar<bool>(u"Moving"));
	EXPECT_EQ(pillar.GetVar<std::vector<LWOOBJID>>(u"pTable").size(), 2u);
	EXPECT_EQ(mover->mDesiredWaypointIndex, 1);
	platform->Run(0.11f);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);

	// One gets off: it stays down
	fire(&player, u"PlayerOffPillar");
	EXPECT_TRUE(pillar.GetVar<bool>(u"Moving"));
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);

	// The check finds the other gone: it rises
	GameMessages::TimerDone check;
	check.name = "CheckOnPlayers";
	pillar.HandleMsg(check);
	EXPECT_FALSE(pillar.GetVar<bool>(u"Moving"));
	EXPECT_TRUE(pillar.GetVar<std::vector<LWOOBJID>>(u"pTable").empty());
	EXPECT_EQ(mover->mDesiredWaypointIndex, 0);
	platform->Run(0.11f);
	platform->Run(1.1f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);

	// On and straight off again before it has left the top: it stays there
	fire(&player, u"PlayerOnPillar");
	EXPECT_EQ(mover->mDesiredWaypointIndex, 1);
	fire(&player, u"PlayerOffPillar");
	EXPECT_FALSE(pillar.GetVar<bool>(u"Moving"));
	EXPECT_EQ(mover->mDesiredWaypointIndex, -1);
	platform->Run(1.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_NE(mover->mState & ePlatformStateFlag::Stopped, 0u);
}

// An object with a mover and a rotator: while the rotator is stopped, the mover turns the object as the client's does.
// Setting off from a waypoint it is put in that waypoint's rotation and gets the angular velocity that brings it to the
// next waypoint's rotation as it gets there (here a quarter turn about y over the 2 s of the way); at the end it is put
// in the waypoint's rotation and stops turning. A rotator that turns again wins over the mover.
TEST_F(MovingPlatformComponentTest, MoverTurnsItsObjectWhileItsRotatorIsStopped) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestMoverTurnPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	second.rotation = glm::angleAxis(3.14159265f / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	info.rot = QuatUtils::IDENTITY;
	info.settings.Insert<bool>(u"platformIsMover", true);
	info.settings.Insert<bool>(u"platformIsRotater", true);
	info.settings.Insert<float>(u"rotY", 0.5f);
	info.settings.Insert<float>(u"rate", 2.0f);
	Entity entity(288300744895900130, info);
	info.settings.values.clear();
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestMoverTurnPath");
	auto* const mover = platform->GetSubComponent(eMoverSubComponentType::mover);
	auto* const rotator = platform->GetSubComponent(eMoverSubComponentType::rotater);
	ASSERT_NE(rotator, nullptr);
	// The rotator stopped at its waypoint, as one never started
	rotator->mState = 12;

	platform->Run(0.11f);
	EXPECT_EQ(mover->mState, 2u);
	EXPECT_NEAR(platform->GetAngularVelocity().y, 3.14159265f / 4.0f, 0.0001f);
	platform->Run(0.89f);
	EXPECT_NEAR(entity.GetPosition().x, 5.0f * 14.0f / 15.0f, 0.001f); // 14 physics steps since it left
	EXPECT_NEAR(entity.GetRotation().w, std::cos(3.14159265f / 8.0f), 0.001f);
	EXPECT_NEAR(entity.GetRotation().y, std::sin(3.14159265f / 8.0f), 0.001f);

	platform->Run(1.2f);
	EXPECT_EQ(mover->mState, 28u);
	EXPECT_EQ(entity.GetRotation(), second.rotation);
	EXPECT_EQ(platform->GetAngularVelocity(), NiPoint3Constant::ZERO);
	platform->Run(1.0f);
	EXPECT_EQ(entity.GetRotation(), second.rotation);

	// The rotator sent turning again: its angular velocity, not the mover's
	platform->StartPathing();
	platform->Run(0.5f);
	EXPECT_NEAR(platform->GetAngularVelocity().y, -3.14159265f / 2.0f, 0.0001f);
}

// The client's angular velocity between two rotations: the shortest way, over the time; none without a turn or a time.
// Its travel time speeds up or slows down evenly between the two speeds.
TEST_F(MovingPlatformComponentTest, AngularVelocityAndTravelTimeAsTheClient) {
	const auto quarter = glm::angleAxis(3.14159265f / 2.0f, glm::vec3(0.0f, 0.0f, 1.0f));
	const auto velocity = CalcAngularVelocity(QuatUtils::IDENTITY, quarter, 2.0f);
	EXPECT_NEAR(velocity.z, 3.14159265f / 4.0f, 0.0001f);
	EXPECT_NEAR(CalcAngularVelocity(quarter, QuatUtils::IDENTITY, 2.0f).z, -3.14159265f / 4.0f, 0.0001f);
	EXPECT_EQ(CalcAngularVelocity(quarter, quarter, 2.0f), NiPoint3Constant::ZERO);
	EXPECT_EQ(CalcAngularVelocity(QuatUtils::IDENTITY, quarter, 0.0f), NiPoint3Constant::ZERO);

	EXPECT_FLOAT_EQ(CalcPlatformTravelTime(NiPoint3(0.0f, 0.0f, 0.0f), NiPoint3(10.0f, 0.0f, 0.0f), 5.0f, 5.0f), 2.0f);
	// From 0 to 10 over 10: the average speed 5
	EXPECT_NEAR(CalcPlatformTravelTime(NiPoint3(0.0f, 0.0f, 0.0f), NiPoint3(10.0f, 0.0f, 0.0f), 0.0f, 10.0f), 2.0f, 0.0001f);
	EXPECT_EQ(CalcPlatformTravelTime(NiPoint3(0.0f, 0.0f, 0.0f), NiPoint3(0.0f, 0.0f, 0.0f), 5.0f, 5.0f), 0.0f);
}

// The client's platform sends Departed as it leaves a waypoint it waited at (with that waypoint), not when it stops
TEST_F(MovingPlatformComponentTest, MoverDepartsAfterItsWait) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestDepartedPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 10.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	second.movingPlatform.wait = 1.0f;
	PathWaypoint third = first;
	third.position = NiPoint3(20.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	Entity entity(288300744895900131, info);
	PlatformMessages messages;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&messages);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestDepartedPath");

	platform->Run(0.05f);
	EXPECT_TRUE(messages.departed.empty());
	platform->Run(0.06f);
	EXPECT_EQ(messages.departed, std::vector<uint32_t>{ 0 });
	platform->Run(1.0f);
	EXPECT_EQ(messages.arrived, std::vector<uint32_t>{ 1 });
	platform->Run(0.5f);
	EXPECT_EQ(messages.departed, std::vector<uint32_t>{ 0 });
	platform->Run(0.51f);
	EXPECT_EQ(messages.departed, (std::vector<uint32_t>{ 0, 1 }));
	platform->Run(1.0f);
	platform->Run(1.0f);
	EXPECT_EQ(messages.arrived, (std::vector<uint32_t>{ 1, 2 }));
	EXPECT_EQ(messages.departed.size(), 2u);
}

// Where the next waypoint is in the same place the client's platform is there at once: waiting at waypoint 0 it
// arrives at waypoint 1 in the first frame, and waits there. On a path of one waypoint it arrives every frame.
TEST_F(MovingPlatformComponentTest, WaypointsInOnePlaceArriveAtOnce) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestSamePlacePath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 10.0f;
	PathWaypoint second = first;
	second.movingPlatform.wait = 2.0f;
	PathWaypoint third = first;
	third.position = NiPoint3(10.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	Entity entity(288300744895900132, info);
	PlatformMessages messages;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&messages);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestSamePlacePath");
	auto* const mover = platform->GetMoverSubComponent();
	EXPECT_EQ(mover->mState, 9u);

	platform->Run(0.05f);
	EXPECT_EQ(messages.arrived, std::vector<uint32_t>{ 1 });
	EXPECT_EQ(mover->mState, 9u);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_TRUE(messages.departed.empty());
	platform->Run(1.0f);
	EXPECT_EQ(mover->mState, 9u);
	platform->Run(1.0f);
	EXPECT_EQ(messages.departed, std::vector<uint32_t>{ 1 });

	Path single;
	single.pathType = PathType::MovingPlatform;
	single.pathName = "TestOneWaypointPath";
	single.pathBehavior = PathBehavior::Loop;
	single.pathWaypoints = { first };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(single);
	Entity alone(288300744895900133, info);
	PlatformMessages aloneMessages;
	alone.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&aloneMessages);
	auto* const alonePlatform = alone.AddComponent<MovingPlatformComponent>(-1, "TestOneWaypointPath");
	alonePlatform->Run(0.05f);
	alonePlatform->Run(0.05f);
	alonePlatform->Run(0.05f);
	EXPECT_EQ(aloneMessages.arrived, (std::vector<uint32_t>{ 0, 0, 0 }));
	EXPECT_TRUE(aloneMessages.departed.empty());
}

// SG_TARGET.lua: a target scores its spawn data's score; at the last waypoint of its path it despawns a moment later
// (1 s, 2 s on a moving platform) when its spawn data says so, silently (no hit); at the others it does not
TEST_F(MovingPlatformComponentTest, ShootingGalleryTargetAtTheEndOfItsPath) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestTargetPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.speed = 10.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	ShootingGallery::SpawnData spawnData{};
	spawnData.sdScore = 1500;
	spawnData.sdMovingPlat = true;
	spawnData.sdDespawnTime = true;
	info.settings.Insert<std::string>(u"attached_path", "TestTargetPath");
	Entity entity(288300744895900134, info);
	info.settings.values.clear();
	entity.SetVar<ShootingGallery::SpawnData>(u"SpawnData", spawnData);
	SgTarget script;
	EXPECT_EQ(SgTarget::GetActivityPoints(&entity), 1500);

	script.OnWaypointReached(&entity, 0);
	entity.Update(0.0f);
	EXPECT_FALSE(entity.HasTimer("Despawn"));
	script.OnWaypointReached(&entity, 1);
	entity.Update(0.0f);
	EXPECT_TRUE(entity.HasTimer("Despawn"));
	EXPECT_FALSE(SgTarget::DiedSilently(&entity));
}

// SG_TARGET.lua's PlayAim: only a waypoint whose first action is PlayAim names an animation
TEST_F(MovingPlatformComponentTest, ShootingGalleryTargetPlayAimAction) {
	PathWaypoint waypoint;
	EXPECT_EQ(SgTarget::GetPlayAimAnimation(waypoint), "");
	waypoint.actions = { { "PlayAim", "attack" } };
	EXPECT_EQ(SgTarget::GetPlayAimAnimation(waypoint), "attack");
	waypoint.actions = { { "delay", "1" }, { "PlayAim", "attack" } };
	EXPECT_EQ(SgTarget::GetPlayAimAnimation(waypoint), "");

	// A target without the animation (no render component) arrives there as at any other waypoint
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestAimPath";
	path.pathBehavior = PathBehavior::Once;
	PathWaypoint first;
	first.speed = 10.0f;
	first.actions = { { "PlayAim", "attack" } };
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);
	info.settings.Insert<std::string>(u"attached_path", "TestAimPath");
	Entity entity(288300744895900140, info);
	info.settings.values.clear();
	entity.SetVar<ShootingGallery::SpawnData>(u"SpawnData", ShootingGallery::SpawnData{});
	SgTarget script;
	script.OnWaypointReached(&entity, 0);
	entity.Update(0.0f);
	EXPECT_FALSE(entity.HasTimer("Despawn"));
}

// SG_TARGET.lua's ChangeSpeed timer: it starts again every time it runs (5 s); Despawn cancels it
TEST_F(MovingPlatformComponentTest, ShootingGalleryTargetChangeSpeedTimer) {
	Entity entity(288300744895900141, info);
	SgTarget script;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	GameMessages::TimerDone timer;
	timer.name = "ChangeSpeed";
	entity.HandleMsg(timer);
	entity.Update(0.0f);
	EXPECT_TRUE(entity.HasTimer("ChangeSpeed"));
	EXPECT_FALSE(SgTarget::DiedSilently(&entity));
	timer.name = "Despawn";
	entity.HandleMsg(timer);
	entity.Update(0.0f);
	EXPECT_FALSE(entity.HasTimer("ChangeSpeed"));
	EXPECT_TRUE(SgTarget::DiedSilently(&entity));
}

// SG_TARGET.lua's GetActivityPoints writes the points as user data 5 on the target's own activity, for the zone
// control's activity user (none here: no zone control)
TEST_F(MovingPlatformComponentTest, ShootingGalleryTargetWritesItsTimeScore) {
	Entity entity(288300744895900142, info);
	ShootingGallery::SpawnData spawnData{};
	spawnData.sdScore = 500;
	entity.SetVar<ShootingGallery::SpawnData>(u"SpawnData", spawnData);
	auto* const activity = entity.AddComponent<ScriptedActivityComponent>(-1);
	EXPECT_EQ(SgTarget::GetActivityPoints(&entity), 500);
	EXPECT_FLOAT_EQ(activity->GetActivityValue(LWOOBJID_EMPTY, 5), 500.0f);
	EXPECT_FLOAT_EQ(activity->GetActivityValue(LWOOBJID_EMPTY, 0), 0.0f);

	Entity noData(288300744895900143, info);
	auto* const otherActivity = noData.AddComponent<ScriptedActivityComponent>(-1);
	EXPECT_EQ(SgTarget::GetActivityPoints(&noData), 0);
	EXPECT_FALSE(otherActivity->PlayerHasActivityData(LWOOBJID_EMPTY));
}

// The NJ falling tile's sounds in the live captures: shaking when stepped on, landing at waypoint 1 (then the shaking
// stops), rising when sent back, and the rising stops at waypoint 0
TEST_F(MovingPlatformComponentTest, FallingTileSoundsLikeLive) {
	const std::string shake = "{b7b848ad-7db0-4d51-a664-e38b386607dc}";
	const std::string land = "{7665b557-a611-4718-8bb1-9bb1fb0f8f0f}";
	const std::string rise = "{6f07abbd-1710-4047-8d54-e772c22a970f}";
	Entity entity(288300744895900110, info);
	FallingTile script;
	auto* const mock = static_cast<dServerMock*>(Game::server);
	// The bytes of each message sent since the last call
	const auto sent = [&]() {
		std::vector<std::vector<uint8_t>> out;
		for (const auto& packet : mock->GetSentPackets()) out.push_back(packet.bytes);
		mock->ClearSentPackets();
		return out;
	};
	const auto bytes = [&](const GameMessages::NetGameMsg& msg) {
		msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
		auto out = sent();
		return out.empty() ? std::vector<uint8_t>{} : out.back();
	};
	const auto id = entity.GetObjectID();
	mock->ClearSentPackets();

	GameMessages::CollisionPhantom phantom;
	phantom.other = &entity;
	script.OnCollisionPhantom(&entity, phantom);
	auto got = sent();
	const auto playShake = bytes(GameMessages::PlayNDAudioEmitter(id, shake));
	EXPECT_NE(std::ranges::find(got, playShake), got.end());

	script.OnWaypointReached(&entity, 1);
	got = sent();
	ASSERT_EQ(got.size(), 2u);
	EXPECT_EQ(got[0], bytes(GameMessages::PlayNDAudioEmitter(id, land)));
	EXPECT_EQ(got[1], bytes(GameMessages::StopNDAudioEmitter(id, shake)));

	script.OnWaypointReached(&entity, 0);
	got = sent();
	ASSERT_EQ(got.size(), 1u);
	EXPECT_EQ(got[0], bytes(GameMessages::StopNDAudioEmitter(id, rise)));
}

namespace {
	// A millstone path of the Fire Temple (firetemple.luz): one place, the rotations about y, 5 s a stretch (time based)
	void AddMillstonePath(const std::string& name, const NiPoint3& position, const std::vector<NiQuaternion>& rotations) {
		Path path;
		path.pathType = PathType::MovingPlatform;
		path.pathName = name;
		path.pathBehavior = PathBehavior::Loop;
		path.movingPlatform.timeBasedMovement = 1;
		for (const auto& rotation : rotations) {
			PathWaypoint waypoint;
			waypoint.position = position;
			waypoint.rotation = rotation;
			waypoint.speed = 5.0f;
			path.pathWaypoints.push_back(waypoint);
		}
		const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);
	}

	// The turn about y in degrees, carried on from the last one (no jump of a full turn)
	float Unwrap(const NiQuaternion& rotation, const float last) {
		float yaw = 2.0f * std::atan2(rotation.y, rotation.w) * 180.0f / 3.14159265f;
		while (yaw - last > 180.0f) yaw -= 360.0f;
		while (yaw - last < -180.0f) yaw += 360.0f;
		return yaw;
	}
}

// MillstoneC: four waypoints a quarter turn apart. Each stretch turns the short way, as the client's angular velocity,
// so the millstone keeps turning the same way, a full turn a lap, without a jump at any waypoint
TEST_F(MovingPlatformComponentTest, FireTempleMillstoneTurnsAFullCircle) {
	const NiPoint3 position(-1048.3772f, 329.40533f, -538.69922f);
	AddMillstonePath("TestMillstoneC", position, {
		NiQuaternion(1.0f, 0.0f, -0.0f, 0.0f), NiQuaternion(0.707107f, 0.0f, -0.707107f, 0.0f),
		NiQuaternion(0.0f, 0.0f, 1.0f, 0.0f), NiQuaternion(0.707107f, 0.0f, 0.707107f, 0.0f) });
	info.pos = position;
	info.rot = QuatUtils::IDENTITY;
	Entity entity(288300744895900140, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestMillstoneC");
	float yaw = 0.0f;
	float largestStep = 0.0f;
	for (int32_t frame = 0; frame < 15 * 42; frame++) {
		platform->Run(1.0f / 15.0f);
		const float next = Unwrap(entity.GetRotation(), yaw);
		EXPECT_LE(next, yaw + 0.001f) << "frame " << frame;
		largestStep = std::max(largestStep, yaw - next);
		yaw = next;
	}
	// Two laps of 4 x (5 s + the wait, 0.1 s in whole physics steps) in 42 s, and some of the next stretch
	EXPECT_LT(yaw, -720.0f);
	EXPECT_GT(yaw, -760.0f);
	EXPECT_LT(largestStep, 90.0f / 75.0f + 0.01f);
}

// MillstoneB: a quarter turn one way (to 181 degrees), the short way back to -1 (178 degrees the other way) and a
// quarter turn on to the start; the client's shortest turns, never the long way round
TEST_F(MovingPlatformComponentTest, FireTempleMillstoneTurnsTheShortWay) {
	const NiPoint3 position(-1135.88037f, 329.42001f, -538.77277f);
	AddMillstonePath("TestMillstoneB", position, {
		NiQuaternion(0.707107f, 0.0f, -0.707107f, 0.0f), NiQuaternion(-0.008727f, 0.0f, 0.999962f, 0.0f),
		NiQuaternion(0.999962f, 0.0f, -0.008727f, 0.0f) });
	info.pos = position;
	info.rot = NiQuaternion(0.707107f, 0.0f, -0.707107f, 0.0f);
	Entity entity(288300744895900141, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestMillstoneB");
	float yaw = -90.0f;
	float lowest = yaw;
	float highest = yaw;
	for (int32_t frame = 0; frame < 15 * 31; frame++) {
		platform->Run(1.0f / 15.0f);
		const float next = Unwrap(entity.GetRotation(), yaw);
		EXPECT_LT(std::abs(next - yaw), 180.0f / 75.0f + 0.01f) << "frame " << frame;
		yaw = next;
		lowest = std::min(lowest, yaw);
		highest = std::max(highest, yaw);
	}
	EXPECT_NEAR(lowest, -179.0f, 0.1f);
	EXPECT_NEAR(highest, -1.0f, 0.1f);
}

// A mover on a time based path turned round between two waypoints starts the stretch's clock again, as the client's
// (ProcessStateChange zeroes the time travelled): from where it is it takes the whole stretch's time at the whole
// stretch's speed, so it goes past the waypoint it turned back to by as far as it had come
TEST_F(MovingPlatformComponentTest, TimeBasedMoverTurnedRoundRestartsTheStretch) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestTimeTurnPath";
	path.pathBehavior = PathBehavior::Once;
	path.movingPlatform.timeBasedMovement = 1;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 5.0f; // seconds to the next waypoint
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	path.pathWaypoints = { first, second };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	Entity entity(288300744895900150, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestTimeTurnPath");
	auto* const mover = platform->GetMoverSubComponent();
	platform->GotoWaypoint(1);
	for (int32_t i = 0; i < 15 * 3; i++) platform->Run(1.0f / 15.0f);
	ASSERT_EQ(mover->mState & 2u, 2u);
	const float turnedAt = entity.GetPosition().x;
	EXPECT_GT(turnedAt, 3.0f);
	EXPECT_LT(turnedAt, 7.0f);

	platform->GotoWaypoint(0);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 1u);
	EXPECT_EQ(mover->mNextWaypointIndex, 0u);
	EXPECT_EQ(mover->mMoveTimeElapsed, 0.0f);
	EXPECT_EQ(mover->mPercentBetweenPoints, 0.0f);
	// Just before the whole stretch's time is up it has gone nearly the whole stretch back, at the whole stretch's
	// speed: past waypoint 0 by nearly as far as it had come (it arrives when the time is up)
	for (int32_t i = 0; i < 15 * 5 - 3; i++) platform->Run(1.0f / 15.0f);
	EXPECT_NEAR(entity.GetPosition().x, turnedAt - 10.0f * 72.0f / 75.0f, 0.75f);
	EXPECT_LT(entity.GetPosition().x, -2.0f);
}

// The Nimbus Station concert platforms (L_AG_STAGE_PLATFORMS on a bounce path, issue 760): stopped where they load, a
// StartPathing from the stage quick builds sends them out along their path, they wait at its end and come back, and
// their script stops them at waypoint 0
TEST_F(MovingPlatformComponentTest, ConcertPlatformGoesOutAndBackOnStartPathing) {
	Path path;
	path.pathType = PathType::MovingPlatform;
	path.pathName = "TestConcertPlatform";
	path.pathBehavior = PathBehavior::Bounce;
	PathWaypoint first;
	first.position = NiPoint3(0.0f, 0.0f, 0.0f);
	first.speed = 10.0f;
	first.movingPlatform.wait = 2.0f;
	PathWaypoint second = first;
	second.position = NiPoint3(10.0f, 0.0f, 0.0f);
	second.movingPlatform.wait = 0.0f;
	PathWaypoint third = first;
	third.position = NiPoint3(20.0f, 0.0f, 0.0f);
	third.movingPlatform.wait = 5.0f;
	path.pathWaypoints = { first, second, third };
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	info.pos = NiPoint3(0.0f, 0.0f, 0.0f);
	Entity entity(288300744895900140, info);
	entity.AddComponent<SimplePhysicsComponent>(-1);
	AgStagePlatforms script;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	auto* const platform = entity.AddComponent<MovingPlatformComponent>(-1, "TestConcertPlatform");
	auto* const mover = platform->GetMoverSubComponent();
	script.OnStartup(&entity);
	const auto run = [platform](const float seconds) {
		for (float t = 0.0f; t < seconds; t += 0.05f) platform->Run(0.05f);
	};

	// Stays where it loaded until started
	run(5.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mState & ePlatformStateFlag::Travelling, 0u);
	EXPECT_EQ(entity.GetPosition(), NiPoint3(0.0f, 0.0f, 0.0f));

	// 2 s wait at waypoint 0, then 2 s out to the end, where it waits 5 s
	platform->StartPathing();
	run(5.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 2u);
	EXPECT_NEAR(entity.GetPosition().x, 20.0f, 0.01f);

	// Back again after its wait, and stopped there for good
	run(8.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mState & ePlatformStateFlag::Travelling, 0u);
	run(10.0f);
	EXPECT_EQ(mover->mCurrentWaypointIndex, 0u);
	EXPECT_EQ(mover->mState & ePlatformStateFlag::Travelling, 0u);
	EXPECT_NEAR(entity.GetPosition().x, 0.0f, 0.01f);
}
