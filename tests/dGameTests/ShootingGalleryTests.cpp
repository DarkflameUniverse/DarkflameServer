// The shooting gallery scripts (SG_CANNON.lua and the shared code): streaks, scores, reward models, paths, spawn
// times, the wave timers, and the activity timers they run on.

#include "GameDependencies.h"

#include "Entity.h"
#include "WorldConfig.h"
#include "dZoneManager.h"
#include "GameMessages.h"
#include "ActivityManager.h"
#include "ai/MINIGAME/SG_GF/GfShootingGalleryData.h"
#include "ai/MINIGAME/SG_GF/SERVER/SGCannon.h"
#include "ai/MINIGAME/SG_AG/AgShootingGalleryData.h"
#include "ai/MINIGAME/SG_AG/AgSgCannonServer.h"
#include "ai/MINIGAME/SG_AG/AgZoneSgServer.h"
#include "CppScripts.h"
#include "ai/MINIGAME/ShootingGallery/ShootingGalleryLogic.h"
#include "ai/MINIGAME/ShootingGallery/ShootingGalleryCannon.h"
#include "ShootingGalleryComponent.h"
#include "ActivityMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "dComponentsTests/ReplicaLiveBits.h"
#include "InventoryComponent.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "RenderComponent.h"
#include "ScriptComponent.h"
#include "SimplePhysicsComponent.h"
#include "SkillComponent.h"

#include <gtest/gtest.h>

using namespace ShootingGallery;

namespace {
	// Records the activity timers it is told of
	class TimerRecorder : public ActivityManager {
	public:
		void OnActivityTimerUpdate(Entity* self, const std::string& name, float_t timeRemaining, float_t elapsedTime) override {
			updates.push_back(name);
		}
		void OnActivityTimerDone(Entity* self, const std::string& name) override { done.push_back(name); }
		std::vector<std::string> updates;
		std::vector<std::string> done;
	};

	// A spawn table entry with the fields the spawn time reads
	Spawn MakeSpawn(const float initMin, const float initMax, const bool respawn, const float minTime, const float maxTime) {
		Spawn spawn;
		spawn.initSpawnTimeMin = initMin;
		spawn.initSpawnTimeMax = initMax;
		spawn.bRespawn = respawn;
		spawn.minTime = minTime;
		spawn.maxTime = maxTime;
		return spawn;
	}
};

class ShootingGalleryTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// getCurrentBonus: a third of the streak, the streak capped at 12
TEST(ShootingGalleryLogicTest, StreakBonus) {
	EXPECT_EQ(Logic::GetCurrentBonus(0), 0);
	EXPECT_EQ(Logic::GetCurrentBonus(2), 0);
	EXPECT_EQ(Logic::GetCurrentBonus(3), 1);
	EXPECT_EQ(Logic::GetCurrentBonus(8), 2);
	EXPECT_EQ(Logic::GetCurrentBonus(12), 4);
	EXPECT_EQ(Logic::GetCurrentBonus(40), 4);

	// registerHit: the bonus only for points of 0 or more
	EXPECT_EQ(Logic::ApplyStreakBonus(1500, 0), 1500);
	EXPECT_EQ(Logic::ApplyStreakBonus(1500, 3), 3000);
	EXPECT_EQ(Logic::ApplyStreakBonus(500, 12), 2500);
	EXPECT_EQ(Logic::ApplyStreakBonus(-1000, 9), -1000);
}

// updateStreak: marks 1 and 2, mark 3 (with the multiplier) on a whole three, none past 12
TEST(ShootingGalleryLogicTest, StreakMarks) {
	EXPECT_EQ(Logic::GetStreakMark(0), Logic::StreakMark::UNMARK_ALL);
	EXPECT_EQ(Logic::GetStreakMark(1), Logic::StreakMark::MARK1);
	EXPECT_EQ(Logic::GetStreakMark(2), Logic::StreakMark::MARK2);
	EXPECT_EQ(Logic::GetStreakMark(3), Logic::StreakMark::MARK3);
	EXPECT_EQ(Logic::GetStreakMark(7), Logic::StreakMark::MARK1);
	EXPECT_EQ(Logic::GetStreakMark(12), Logic::StreakMark::MARK3);
	EXPECT_EQ(Logic::GetStreakMark(13), Logic::StreakMark::NONE);
}

// registerHit: the reward model's percent, capped at 100
TEST(ShootingGalleryLogicTest, RewardModelPercent) {
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(25000, 50000), 50.0f);
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(50000, 50000), 100.0f);
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(90000, 50000), 100.0f);
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(50000, 100000), 50.0f);
	// round(x, 0) is floor(x + 0.5)
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(1250, 100000), 1.0f);
	EXPECT_FLOAT_EQ(Logic::GetRewardPercent(-1000, 50000), -2.0f);
}

// RecordPlayerWaveScore: each wave keeps the score made in it
TEST(ShootingGalleryLogicTest, WaveScores) {
	std::vector<int32_t> playerScore(3, 0);
	Logic::RecordPlayerWaveScore(playerScore, 0, 0);
	EXPECT_EQ(playerScore, (std::vector<int32_t>{ 0, 0, 0 }));
	Logic::RecordPlayerWaveScore(playerScore, 4000, 1);
	Logic::RecordPlayerWaveScore(playerScore, 10000, 2);
	Logic::RecordPlayerWaveScore(playerScore, 9000, 3);
	EXPECT_EQ(playerScore, (std::vector<int32_t>{ 4000, 6000, -1000 }));

	// showSummaryDialog
	EXPECT_EQ(Logic::GetRewardsString(9000, playerScore, 20, 12, 5), "9000_4000_6000_-1000_20_12_5");
	EXPECT_EQ(Logic::GetRewardsString(0, {}, 0, 0, 0), "0_0_0_0_0_0_0");

	// stopGame's hit share
	EXPECT_FLOAT_EQ(Logic::GetAccuracy(0, 0), 0.0f);
	EXPECT_FLOAT_EQ(Logic::GetAccuracy(20, 5), 0.75f);
}

// GetRandomPath, with the original's quirks
TEST(ShootingGalleryLogicTest, RandomPath) {
	const std::vector<std::string> two = { "A", "B" };
	int32_t lastHigh = 0;
	const auto highest = [&lastHigh](const int32_t low, const int32_t high) { lastHigh = high; return high; };

	// No path is left out unless it is both the last path and the last random one
	EXPECT_EQ(Logic::GetRandomPath(two, "A", "B", highest), "B");
	EXPECT_EQ(lastHigh, 2);
	// Both: one less to pick from, and the pick is from the unfiltered list (so the last one, B, is left out)
	EXPECT_EQ(Logic::GetRandomPath(two, "B", "B", highest), "A");
	EXPECT_EQ(lastHigh, 1);

	// One path: none when it was the last random path
	const std::vector<std::string> one = { "A" };
	EXPECT_EQ(Logic::GetRandomPath(one, std::nullopt, std::nullopt, highest), "A");
	EXPECT_EQ(Logic::GetRandomPath(one, std::nullopt, "A", highest), std::nullopt);
	EXPECT_EQ(Logic::GetRandomPath(one, "A", "B", highest), "A");
}

// SpawnObject's timer: at least 1 s; the initial times only when both are above 0
TEST(ShootingGalleryLogicTest, SpawnTimes) {
	const auto ship = MakeSpawn(0.0f, 2.0f, true, 0.0f, 2.0f);
	EXPECT_EQ(Logic::GetSpawnTime(ship, true, 0.9f), 1.0f);
	EXPECT_EQ(Logic::GetSpawnTime(ship, false, 0.25f), 1.0f);
	EXPECT_EQ(Logic::GetSpawnTime(ship, false, 0.75f), 1.5f);

	const auto duck = MakeSpawn(5.0f, 10.0f, true, 5.0f, 10.0f);
	EXPECT_EQ(Logic::GetSpawnTime(duck, true, 0.5f), 7.5f);
	EXPECT_EQ(Logic::GetSpawnTime(duck, false, 0.0f), 5.0f);

	const auto once = MakeSpawn(0.0f, 0.0f, false, 0.0f, 0.0f);
	EXPECT_EQ(Logic::GetSpawnTime(once, true, 0.5f), 1.0f);
	EXPECT_EQ(Logic::GetSpawnTime(once, false, 0.5f), std::nullopt);

	EXPECT_EQ(Logic::GetTimerNumber("EndWave2", "EndWave"), 2u);
	EXPECT_EQ(Logic::GetTimerNumber("DoSpawn12", "DoSpawn"), 12u);
	EXPECT_EQ(Logic::GetTimerNumber("DoSpawn", "DoSpawn"), std::nullopt);
	EXPECT_EQ(Logic::GetTimerNumber("SpawnWave1", "EndWave"), std::nullopt);
}

// GF's data: three waves of 30 s, the super charge cannon ball, the original's table (waves of 5, 8 and 11 spawns)
TEST(ShootingGalleryLogicTest, GfData) {
	const auto& constants = GfShootingGalleryData::GetConstants();
	EXPECT_EQ(constants.NUM_WAVES(), 3u);
	EXPECT_EQ(constants.waveTimeLimits.front(), 30.0f);
	EXPECT_EQ(constants.CANNON_SUPER_CHARGE, 6297);
	EXPECT_EQ(constants.Score_Reward.size(), 5u);
	EXPECT_EQ(constants.Score_LootMatrix.size(), 5u);

	const auto table = GfShootingGalleryData::GetTargetSettings();
	ASSERT_EQ(table.size(), 3u);
	EXPECT_EQ(table[0].size(), 5u);
	EXPECT_EQ(table[1].size(), 8u);
	EXPECT_EQ(table[2].size(), 11u);
	// Wave 1's first sub runs at 10, wave 2's fourth ship scores 1500, wave 3's last friendly takes FShip 3 / 4
	EXPECT_EQ(table[0][2].speed, 10.0f);
	EXPECT_EQ(table[1][3].score, 1500);
	EXPECT_EQ(table[2][10].path, (std::vector<std::string>{ "Wave_3_FShip_3", "Wave_3_FShip_4" }));
}

// AG's data (L_AG_ZONE_SG_SERVER / L_AG_SG_CANNON_SERVER): the Duck SG Cannon, no muzzle offset, AG's loot
// matrices, waves of 7, 10 and 15 Stromling / Mech / Spiderling spawns
TEST(ShootingGalleryLogicTest, AgData) {
	const auto& constants = AgShootingGalleryData::GetConstants();
	EXPECT_EQ(constants.CANNON_TEMPLATEID, 7583);
	EXPECT_EQ(constants.ActivityID, 7583u);
	EXPECT_EQ(constants.PROJECTILE_TEMPLATEID, 7833);
	EXPECT_EQ(constants.CANNON_SUPER_CHARGE, 7849);
	EXPECT_EQ(constants.CANNON_SKILL, 397u);
	EXPECT_EQ(constants.CANNON_SUPERCHARGE_SKILL, 398u);
	EXPECT_EQ(constants.IMPACT_SKILLID, 396u);
	EXPECT_EQ(constants.CANNON_PLAYER_OFFSET, NiPoint3(0.0f, 0.0f, -3.0f));
	EXPECT_FLOAT_EQ(constants.CANNON_VELOCITY, 220.0f);
	EXPECT_FLOAT_EQ(constants.CANNON_REFIRE_RATE, 400.0f);
	EXPECT_FALSE(constants.CANNON_BARREL_OFFSET.has_value());
	EXPECT_EQ(constants.Score_LootMatrix, (std::vector<uint32_t>{ 279, 280, 281, 282, 283 }));
	EXPECT_EQ(constants.NUM_WAVES(), 3u);

	const auto table = AgShootingGalleryData::GetTargetSettings();
	ASSERT_EQ(table.size(), 3u);
	EXPECT_EQ(table[0].size(), 7u);
	EXPECT_EQ(table[1].size(), 10u);
	EXPECT_EQ(table[2].size(), 15u);
	// Wave 1's third Stromling runs at 5; wave 2's first Mech scores 2000 on Mech 5 / 6; wave 3's last Mech takes
	// Mech 2 / 3 from 12 to 15 s
	EXPECT_EQ(table[0][2].speed, 5.0f);
	EXPECT_EQ(table[1][1].id, 6253);
	EXPECT_EQ(table[1][1].score, 2000);
	EXPECT_EQ(table[1][1].path, (std::vector<std::string>{ "Mech_5", "Mech_6" }));
	EXPECT_EQ(table[2][7].id, 6359);
	EXPECT_EQ(table[2][14].path, (std::vector<std::string>{ "Mech_2", "Mech_3" }));
	EXPECT_EQ(table[2][14].initSpawnTimeMin, 12.0f);
	EXPECT_EQ(table[2][14].initSpawnTimeMax, 15.0f);
}

// Activity timers keep a name with '_' in it, and a timer started again under its name starts over
TEST_F(ShootingGalleryTest, ActivityTimerNames) {
	Entity entity(288300744895900200, info);
	TimerRecorder script;

	GameMessages::TimerDone superCharge;
	superCharge.name = "ActivityTimer_Super_Charge_Timer";
	script.ActivityTimerStart(&entity, "Super_Charge_Timer", 1.0f, 2.0f);
	script.OnTimerDone(&entity, superCharge);
	EXPECT_EQ(script.updates, (std::vector<std::string>{ "Super_Charge_Timer" }));
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&entity, "Super_Charge_Timer"), 1.0f);

	// Started over: its time runs from 0 again, one timer
	script.ActivityTimerStart(&entity, "Super_Charge_Timer", 1.0f, 2.0f);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&entity, "Super_Charge_Timer"), 2.0f);
	script.OnTimerDone(&entity, superCharge);
	script.OnTimerDone(&entity, superCharge);
	EXPECT_EQ(script.done, (std::vector<std::string>{ "Super_Charge_Timer" }));
	script.OnTimerDone(&entity, superCharge);
	EXPECT_EQ(script.done.size(), 1u);
}

// A timer its own update stops goes no further (the Castle Defense prototype stops its countdown in it); one its
// update starts over has only its new next step
TEST_F(ShootingGalleryTest, ActivityTimerStoppedOrRestartedInItsUpdate) {
	class SelfStopping : public ActivityManager {
	public:
		bool restart = false;
		int32_t updates = 0;
		void OnActivityTimerUpdate(Entity* self, const std::string& name, float_t, float_t) override {
			updates++;
			if (restart) ActivityTimerStart(self, name, 1.0f);
			else ActivityTimerStop(self, name);
		}
	};
	Entity entity(288300744895900202, info);
	GameMessages::TimerDone tick;
	tick.name = "ActivityTimer_countdown";

	SelfStopping stopping;
	stopping.ActivityTimerStart(&entity, "countdown", 1.0f);
	entity.Update(0.0f);
	stopping.OnTimerDone(&entity, tick);
	entity.Update(0.0f);
	EXPECT_EQ(stopping.updates, 1);
	EXPECT_FALSE(entity.HasTimer("ActivityTimer_countdown"));
	stopping.OnTimerDone(&entity, tick);
	EXPECT_EQ(stopping.updates, 1);

	Entity other(288300744895900203, info);
	SelfStopping restarting;
	restarting.restart = true;
	restarting.ActivityTimerStart(&other, "countdown", 1.0f);
	other.Update(0.0f);
	restarting.OnTimerDone(&other, tick);
	EXPECT_FLOAT_EQ(restarting.ActivityTimerGetCurrentTime(&other, "countdown"), 0.0f);
}

// The waves: a wave ends (EndWave<n>), the next starts after the pause (SpawnWave<n + 1>); the last wave's
// SpawnWave runs to GameOver with no EndWave
TEST_F(ShootingGalleryTest, WaveTimers) {
	Entity cannon(288300744895900201, info);
	SGCannon script;
	auto& state = script.GetState(&cannon);
	state.spawns = script.TargetSettings();
	state.GameStarted = true;
	state.ThisWave = 1;
	state.TIME_LIMIT = 30.0f;

	script.OnActivityTimerDone(&cannon, "EndWave1");
	EXPECT_EQ(state.ThisWave, 2u);
	EXPECT_FALSE(state.WaveStatus);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "SpawnWave2"), 7.0f);

	// A wave that starts spawns each of its targets on a timer, and ends after its time
	script.OnActivityTimerDone(&cannon, "SpawnWave2");
	EXPECT_TRUE(state.WaveStatus);
	EXPECT_TRUE(state.Started);
	EXPECT_EQ(state.SpawnNum, 8u);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "EndWave2"), 30.0f);
	// Ships start at 1 s (initial times of 0), the duck at 5 to 10 s
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "DoSpawn1"), 1.0f);
	const auto duckTime = script.ActivityTimerGetRemainingTime(&cannon, "DoSpawn7");
	EXPECT_GE(duckTime, 5.0f);
	EXPECT_LE(duckTime, 10.0f);

	state.ThisWave = 3;
	script.OnActivityTimerDone(&cannon, "SpawnWave3");
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "GameOver"), 30.0f);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "EndWave3"), 0.0f);
}

// onActivityNotify: a shot with no kills is a miss and ends the streak; a super charged one is not
TEST_F(ShootingGalleryTest, MissesAndTheSuperCharge) {
	Entity cannon(288300744895900202, info);
	SGCannon script;
	auto& state = script.GetState(&cannon);
	state.m_curStreak = 5;

	GameMessages::ActivityNotify superShot;
	superShot.notification.Insert<int32_t>(u"shot_done", 6297);
	script.OnActivityNotify(&cannon, superShot);
	EXPECT_EQ(state.m_curStreak, 5);
	EXPECT_EQ(state.m_misses, 0);

	GameMessages::ActivityNotify shot;
	shot.notification.Insert<int32_t>(u"shot_done", 1822);
	script.OnActivityNotify(&cannon, shot);
	EXPECT_EQ(state.m_curStreak, 0);
	EXPECT_EQ(state.m_misses, 1);

	// A friendly hit before the shot's end also ends the streak
	state.m_curStreak = 4;
	state.friendly_hit = true;
	state.CannonBallKills = { 1 };
	script.OnActivityNotify(&cannon, shot);
	EXPECT_EQ(state.m_curStreak, 0);
	EXPECT_FALSE(state.friendly_hit);
	EXPECT_TRUE(state.CannonBallKills.empty());
}

// The super charge: paused outside a wave with its time kept, resumed with that time (0 is a time)
TEST_F(ShootingGalleryTest, SuperChargeTimerPausesBetweenWaves) {
	Entity cannon(288300744895900203, info);
	SGCannon script;
	auto& state = script.GetState(&cannon);
	state.spawns = script.TargetSettings();
	state.GameStarted = true;
	state.ThisWave = 2;
	state.TIME_LIMIT = 30.0f;
	state.Super_Charge_Paused = true;
	state.Current_Super_Charged_Time = 4.0f;

	script.OnActivityTimerDone(&cannon, "SpawnWave2");
	EXPECT_TRUE(state.Super_Charge_Active);
	EXPECT_FALSE(state.Super_Charge_Paused);
	EXPECT_EQ(state.Current_Super_Charged_Time, 0.0f);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "Super_Charge_Timer"), 4.0f);

	script.OnActivityTimerDone(&cannon, "EndWave2");
	EXPECT_TRUE(state.Super_Charge_Paused);
	EXPECT_EQ(state.Current_Super_Charged_Time, 4.0f);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "Super_Charge_Timer"), 0.0f);
}

// The game's end on the wire, as live (Gnarled Forest Cannon Cove): ActivityStop with bUserCancel false, also when the
// player quit through RequestActivityExit with bUserCancel set
TEST_F(ShootingGalleryTest, ActivityStopNeverCarriesTheCancel) {
	ShootingGalleryCannon::SendActivityStop(288300744895891889, GameMessageTestUtils::ClientAddress(), false);
	const auto& sent = static_cast<dServerMock*>(Game::server)->GetSentPackets();
	ASSERT_EQ(GameMessageTestUtils::SentGameMessageIds(sent), (std::vector{ MessageType::Game::ACTIVITY_STOP }));
	EXPECT_EQ(sent[0].sysAddr, GameMessageTestUtils::ClientAddress());
	EXPECT_EQ(GameMessageTestUtils::FromCapture(sent[0]).bytes, GameMessageTestUtils::FromHex("5305000c00000000b109000000400004980100").bytes);
}

// Quitting the gallery: the activity lets the player go with ActivityExit after the ActivityStop (live)
TEST_F(ShootingGalleryTest, QuittingSendsActivityExit) {
	ShootingGalleryCannon::SendActivityExit(288300744895891889, GameMessageTestUtils::ClientAddress());
	const auto& sent = static_cast<dServerMock*>(Game::server)->GetSentPackets();
	ASSERT_EQ(GameMessageTestUtils::SentGameMessageIds(sent), (std::vector{ MessageType::Game::ACTIVITY_EXIT }));
	EXPECT_EQ(sent[0].sysAddr, GameMessageTestUtils::ClientAddress());
	EXPECT_EQ(GameMessageTestUtils::FromCapture(sent[0]).bytes, GameMessageTestUtils::FromHex("5305000c00000000b1090000004000049601").bytes);
}

// The player's aim goes to the clients through the cannon's serialization, as live: a Cannon Cove
// UpdateShootingGalleryRotation, and the cannon serialization live sent after it (from its dirty flag on); the user is
// live's placeholder for a cannon in use
TEST_F(ShootingGalleryTest, TheAimIsSerializedAsLive) {
	const auto rotation = GameMessageTestUtils::FromLiveClientCapture<GameMessages::UpdateShootingGalleryRotation>(
		"5304000500000000b109000000400004c001007bc4be000000000000000000000000f78890c39e456d430d053240");

	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	DynamicShootingGalleryParams params{};
	params.cameraBarrelOffset = NiPoint3(0.0f, 4.3f, 9.0f);
	params.cannonVelocity = 129.0;
	params.cannonRefireRate = 800.0;
	params.cannonMinDistance = 30.0;
	params.cannonTimeout = -1.0f;
	params.cannonFOV = 58.6f;
	shootingGallery->SetDynamicParams(params);
	shootingGallery->SetCurrentPlayerID(1152921510436607007);
	shootingGallery->SetAim(rotation.angle, rotation.facing, rotation.muzzlePos);

	RakNet::BitStream out;
	shootingGallery->Serialize(out, false);
	// The activity part with one player: flag, count, player, 10 values
	constexpr uint32_t activityBits = 1 + 32 + 64 + 10 * 32;
	// dirty flag, velocity, cooldown, minimum distance, muzzle, angle, facing, player, time limit, field of view
	constexpr uint32_t galleryBits = 1 + 3 * 64 + 7 * 32 + 64 + 2 * 32;
	ASSERT_EQ(out.GetNumberOfBitsUsed(), activityBits + galleryBits);
	out.SetReadOffset(activityBits);
	std::vector<uint8_t> written((galleryBits + 7) / 8);
	ASSERT_TRUE(out.ReadBits(written.data(), galleryBits, false));
	EXPECT_EQ(written, GameMessageTestUtils::FromHex(
		"800000000010302000000000000044a00000000000001f207bc44861cf22b6a186829920003de25f000000000000000000000000008000000060768f8000405fb333352100").bytes);
}

// The game's end: the cannon's serialization carries the player's score, streak and accuracy as activity values
// (live: SetActivityUserData 0, 1 and 2, then the cannon serialized with them; Cannon Cove, 206000 points, streak 20)
TEST_F(ShootingGalleryTest, TheGamesEndValuesAreSerializedAsLive) {
	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	shootingGallery->SetCurrentPlayerID(1152921510436607007);
	shootingGallery->SetActivityValue(1152921510436607007, 0, 206000.0f);
	shootingGallery->SetActivityValue(1152921510436607007, 1, 20.0f);
	shootingGallery->SetActivityValue(1152921510436607007, 2, 1.0f);

	RakNet::BitStream out;
	shootingGallery->Serialize(out, false);
	constexpr uint32_t activityBits = 1 + 32 + 64 + 10 * 32;
	ASSERT_GE(out.GetNumberOfBitsUsed(), activityBits);
	// All but the block's last bit (the last value's lowest, 0 in both), so the comparison ends on a byte
	std::vector<uint8_t> written((activityBits - 1) / 8);
	ASSERT_TRUE(out.ReadBits(written.data(), activityBits - 1, false));
	EXPECT_EQ(written, GameMessageTestUtils::FromHex(
		"808000000f8a3dad80800008001624a4000050208000401f80000000000000000000000000000000000000000000000000000000").bytes);
}

// Leaving the cannon: live serialized it with no activity players and no user afterwards
TEST_F(ShootingGalleryTest, ThePlayerLeavingTheCannonIsNoLongerItsUser) {
	Entity cannon(288300744895891890, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	shootingGallery->SetCurrentPlayerID(1152921510436607007);
	shootingGallery->SetActivityValue(1152921510436607007, 0, 206000.0f);
	shootingGallery->RemoveCurrentPlayer();
	EXPECT_EQ(shootingGallery->GetCurrentPlayerID(), LWOOBJID_EMPTY);
	EXPECT_FALSE(shootingGallery->PlayerHasActivityData(1152921510436607007));

	RakNet::BitStream out;
	shootingGallery->Serialize(out, false);
	bool activityFlag = false;
	uint32_t players = 1;
	ASSERT_TRUE(out.Read(activityFlag));
	ASSERT_TRUE(out.Read(players));
	EXPECT_TRUE(activityFlag);
	EXPECT_EQ(players, 0u);
	bool dirty = false;
	ASSERT_TRUE(out.Read(dirty));
	ASSERT_TRUE(dirty);
	out.IgnoreBits(3 * 64 + 7 * 32);
	LWOOBJID user = 1;
	ASSERT_TRUE(out.Read(user));
	EXPECT_EQ(user, LWOOBJID_EMPTY);
}

// Live (Monkey Brown, Cannon Cove, idx 377): a cannon update with neither the players nor the aim changed wrote neither
// block (2 bits); live wrote the players block only together with the aim block (992 and 219 updates)
TEST_F(ShootingGalleryTest, AnUnchangedCannonWritesNeitherBlock) {
	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	shootingGallery->SetCurrentPlayerID(1152921510436607007);
	RakNet::BitStream changed;
	shootingGallery->Serialize(changed, false);
	EXPECT_GT(changed.GetNumberOfBitsUsed(), 2u);

	RakNet::BitStream unchanged;
	shootingGallery->Serialize(unchanged, false);
	EXPECT_EQ(unchanged.GetNumberOfBitsUsed(), 2u);
	EXPECT_EQ(unchanged.GetData()[0] & 0xc0, 0);
}

namespace {
	// The Cannon Cove cannon (LOT 1864) as live serialized it: simple physics, inventory, script, skill, the gallery and
	// render, with its dynamic params from the construction
	ShootingGalleryComponent& CannonCoveCannon(Entity& cannon) {
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(cannon.GetLOT()), 0);
		cannon.AddComponent<SimplePhysicsComponent>(-1);
		cannon.AddComponent<InventoryComponent>(-1);
		cannon.AddComponent<ScriptComponent>(-1, "", false);
		cannon.AddComponent<SkillComponent>(-1);
		auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
		cannon.AddComponent<RenderComponent>(-1);
		DynamicShootingGalleryParams params{};
		params.cameraBarrelOffset = NiPoint3(0.0f, 4.3f, 9.0f);
		params.cannonVelocity = 129.0;
		params.cannonRefireRate = 800.0;
		params.cannonMinDistance = 30.0;
		params.cannonTimeout = -1.0f;
		params.cannonFOV = 58.6f;
		shootingGallery->SetDynamicParams(params);
		// What the construction left to send
		ReplicaLiveBits::SerializationHex(cannon, 24208);
		return *shootingGallery;
	}
}

// Live (Monkey Brown, Cannon Cove, idx 344, the whole update): a player took the cannon. The activity players with the
// player, and the aim block with live's placeholder as the cannon's user, not the player (461 of 497 live updates); the
// server still knows the real player
TEST_F(ShootingGalleryTest, ACannonInUseHasTheLiveUserPlaceholder) {
	info.lot = 1864;
	Entity cannon(288300744895913723, info);
	auto& shootingGallery = CannonCoveCannon(cannon);
	shootingGallery.SetCurrentPlayerID(1152921507051526996);
	EXPECT_EQ(shootingGallery.GetCurrentPlayerID(), 1152921507051526996);
	EXPECT_EQ(ReplicaLiveBits::SerializationHex(cannon, 24208),
		"27905e0202000000a9b76d220000002000000000000000000000000000000000000000000000000000000000000000000000000000000001"
		"000000000020604000000000000089400000000000003e40000000009a998940000010410000000000000000000000000000000001000000"
		"00c0ed1f000080bf66666a42");
}

// Live (same capture, idx 3524, the whole update): the player left the cannon. No activity players and no user (0)
TEST_F(ShootingGalleryTest, ACannonLeftHasNoUser) {
	info.lot = 1864;
	Entity cannon(288300744895913723, info);
	auto& shootingGallery = CannonCoveCannon(cannon);
	shootingGallery.SetCurrentPlayerID(1152921507051526996);
	shootingGallery.SetAim(0.0f, NiPoint3(0.9999995827674866f, 0.00040018660365603864f, -0.0008719052420929074f), NiPoint3(0.0f, 4.3f, 9.0f));
	ReplicaLiveBits::SerializationHex(cannon, 24208);
	shootingGallery.RemoveCurrentPlayer();
	EXPECT_EQ(ReplicaLiveBits::SerializationHex(cannon, 24208),
		"27905e0200000001000000000020604000000000000089400000000000003e40000000009a9989400000104100000000f9ff7f3f23d0d139"
		"929064ba0000000000000000000080bf66666a42");
}

// The AG gallery's scripts are the ones its cannon (LOT 7583) and zone (1103) name
TEST_F(ShootingGalleryTest, TheAgScriptsAreFound) {
	Entity entity(288300744895900260, info);
	EXPECT_NE(dynamic_cast<AgSgCannonServer*>(CppScripts::GetScript(&entity, "scripts\\02_server\\Minigame\\SG\\L_AG_SG_CANNON_SERVER.lua")), nullptr);
	EXPECT_NE(dynamic_cast<AgZoneSgServer*>(CppScripts::GetScript(&entity, "scripts\\02_server\\Minigame\\SG\\L_AG_ZONE_SG_SERVER.lua")), nullptr);
}

// AG's waves start as the original's: wave 2 has 10 spawns, its first Mech on a timer from 1 s
TEST_F(ShootingGalleryTest, AgWaveSpawns) {
	Entity cannon(288300744895900261, info);
	AgSgCannonServer script;
	auto& state = script.GetState(&cannon);
	state.spawns = script.TargetSettings();
	state.GameStarted = true;
	state.ThisWave = 2;
	state.TIME_LIMIT = 30.0f;

	script.OnActivityTimerDone(&cannon, "SpawnWave2");
	EXPECT_TRUE(state.WaveStatus);
	EXPECT_EQ(state.SpawnNum, 10u);
	EXPECT_FLOAT_EQ(script.ActivityTimerGetRemainingTime(&cannon, "DoSpawn2"), 1.0f);
	const auto mechTime = script.ActivityTimerGetRemainingTime(&cannon, "DoSpawn7");
	EXPECT_GE(mechTime, 5.0f);
	EXPECT_LE(mechTime, 10.0f);
}

// targetEscaped: a target at its path's end during a wave takes 1000 off a score above 0, never below 0, once per
// target; not between waves, and not from a score of 0
TEST_F(ShootingGalleryTest, AgTargetEscapeTakesPointsOff) {
	Entity cannon(288300744895900262, info);
	Entity target(288300744895900263, info);
	Entity other(288300744895900264, info);
	AgSgCannonServer script;
	auto& state = script.GetState(&cannon);
	const auto finished = [&](Entity& from) {
		GameMessages::NotifyObjectEvent notify;
		notify.msg.name = u"FinishedPath";
		notify.sender = &from;
		script.OnNotifyObject(&cannon, notify);
	};

	// Between waves: nothing
	state.m_totalScore = 1500;
	finished(target);
	EXPECT_EQ(state.m_totalScore, 1500);
	EXPECT_EQ(state.lastEscapeID, LWOOBJID_EMPTY);

	state.WaveStatus = true;
	finished(target);
	EXPECT_EQ(state.m_totalScore, 500);
	EXPECT_TRUE(cannon.GetNetworkVar<bool>(u"targetEscaped"));
	EXPECT_EQ(cannon.GetNetworkVar<int32_t>(u"updateScore"), 500);
	const auto& sent = static_cast<dServerMock*>(Game::server)->GetSentPackets();
	EXPECT_EQ(GameMessageTestUtils::SentGameMessageIds(sent),
		(std::vector{ MessageType::Game::SCRIPT_NETWORK_VAR_UPDATE, MessageType::Game::SCRIPT_NETWORK_VAR_UPDATE }));

	// The same target again: once only
	finished(target);
	EXPECT_EQ(state.m_totalScore, 500);

	// Another one: 500 - 1000 is 0
	finished(other);
	EXPECT_EQ(state.m_totalScore, 0);
	EXPECT_EQ(cannon.GetNetworkVar<int32_t>(u"updateScore"), 0);

	// From a score of 0: no change, but the target counts as the last one
	finished(target);
	EXPECT_EQ(state.m_totalScore, 0);
	EXPECT_EQ(state.lastEscapeID, target.GetObjectID());
}

// GF's cannon takes nothing off for a target at its path's end
TEST_F(ShootingGalleryTest, GfTargetAtPathEndTakesNothingOff) {
	Entity cannon(288300744895900265, info);
	Entity target(288300744895900266, info);
	SGCannon script;
	auto& state = script.GetState(&cannon);
	state.WaveStatus = true;
	state.m_totalScore = 1500;
	GameMessages::NotifyObjectEvent notify;
	notify.msg.name = u"FinishedPath";
	notify.sender = &target;
	script.OnNotifyObject(&cannon, notify);
	EXPECT_EQ(state.m_totalScore, 1500);
	EXPECT_TRUE(static_cast<dServerMock*>(Game::server)->GetSentPackets().empty());
}

// The camera is the cannon's config (Cannon Cove's level gives its cannon these two), written in the construction
TEST_F(ShootingGalleryTest, TheCameraIsTheCannonsConfig) {
	Entity cannon(288300744895891889, info);
	cannon.SetVar<std::u16string>(u"activity_camera_pos", u"-327.861\x1f" u"256.9\x1f" u"1.64822");
	cannon.SetVar<std::u16string>(u"activity_camera_lookat_pos", u"-181.432\x1f" u"212.4\x1f" u"2.51822");
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	EXPECT_EQ(shootingGallery->GetStaticParams().cameraPosition, NiPoint3(-327.861f, 256.9f, 1.64822f));
	EXPECT_EQ(shootingGallery->GetStaticParams().cameraLookatPosition, NiPoint3(-181.432f, 212.4f, 2.51822f));

	RakNet::BitStream out;
	shootingGallery->Serialize(out, true);
	// The activity part with no players: flag, count; then the camera
	out.SetReadOffset(1 + 32);
	for (const float expected : { -327.861f, 256.9f, 1.64822f, -181.432f, 212.4f, 2.51822f }) {
		float value{};
		ASSERT_TRUE(out.Read(value));
		EXPECT_EQ(value, expected);
	}
}

// Without the config the camera is 0, 0, 0 (the client then places its own)
TEST_F(ShootingGalleryTest, NoCameraConfigIsZero) {
	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	EXPECT_EQ(shootingGallery->GetStaticParams().cameraPosition, NiPoint3Constant::ZERO);
	EXPECT_EQ(shootingGallery->GetStaticParams().cameraLookatPosition, NiPoint3Constant::ZERO);
}

// SetShootingGalleryParams: what the clients get (velocity, cooldown, minimum distance, muzzle, time limit, field of
// view) and what the server keeps (the player offset, the leaderboard flag)
TEST_F(ShootingGalleryTest, SetShootingGalleryParamsSetsTheSerializedValues) {
	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	GameMessages::SetShootingGalleryParams msg;
	msg.target = cannon.GetObjectID();
	msg.playerPosOffset = NiPoint3(1.0f, 2.0f, 3.0f);
	msg.projectileVelocity = 129.0f;
	msg.cooldown = 800.0f;
	msg.muzzlePosOffset = NiPoint3(0.0f, 4.3f, 9.0f);
	msg.minDistance = 30.0f;
	msg.timeLimit = 30.0f;
	msg.cameraFOV = 58.6f;
	msg.bUseLeaderboards = false;
	ASSERT_TRUE(cannon.HandleMsg(msg));

	RakNet::BitStream out;
	shootingGallery->Serialize(out, false);
	out.SetReadOffset(1 + 32); // the activity part, no players
	bool dirty{};
	ASSERT_TRUE(out.Read(dirty));
	EXPECT_TRUE(dirty);
	double velocity{}, cooldown{}, minDistance{};
	ASSERT_TRUE(out.Read(velocity) && out.Read(cooldown) && out.Read(minDistance));
	EXPECT_EQ(velocity, 129.0);
	EXPECT_EQ(cooldown, 800.0);
	EXPECT_EQ(minDistance, 30.0);
	NiPoint3 muzzle{};
	ASSERT_TRUE(out.Read(muzzle.x) && out.Read(muzzle.y) && out.Read(muzzle.z));
	EXPECT_EQ(muzzle, NiPoint3(0.0f, 4.3f, 9.0f));
	out.IgnoreBits(32 + 3 * 32 + 64); // angle, facing, user
	float timeLimit{}, fov{};
	ASSERT_TRUE(out.Read(timeLimit) && out.Read(fov));
	EXPECT_EQ(timeLimit, 30.0f);
	EXPECT_FLOAT_EQ(fov, 58.6f);
	EXPECT_EQ(shootingGallery->GetPlayerPosOffset(), NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_FALSE(shootingGallery->GetUseLeaderboards());
}

namespace {
	// Where a shot from start with this velocity is when it has come the target's horizontal distance
	float HeightAtTarget(const NiPoint3& start, const NiPoint3& target, const NiPoint3& velocity, const float gravity) {
		const float dx = target.x - start.x, dz = target.z - start.z;
		const float horizontalSpeed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
		const float time = std::sqrt(dx * dx + dz * dz) / horizontalSpeed;
		return start.y + velocity.y * time - 0.5f * gravity * time * time;
	}
}

// Both arcs land on the target at the cannon's speed; the high one is the steeper
TEST(ShootingGalleryFiringTest, BothArcsReachTheTarget) {
	const NiPoint3 start(0.0f, 4.3f, 9.0f), target(60.0f, -12.0f, 140.0f);
	const auto low = ShootingGalleryComponent::BallisticVelocity(start, target, 129.0f, 57.0f, false);
	const auto high = ShootingGalleryComponent::BallisticVelocity(start, target, 129.0f, 57.0f, true);
	ASSERT_TRUE(low.has_value());
	ASSERT_TRUE(high.has_value());
	EXPECT_NEAR(low->Length(), 129.0f, 0.01f);
	EXPECT_NEAR(high->Length(), 129.0f, 0.01f);
	EXPECT_NEAR(HeightAtTarget(start, target, *low, 57.0f), target.y, 0.05f);
	EXPECT_NEAR(HeightAtTarget(start, target, *high, 57.0f), target.y, 0.05f);
	EXPECT_GT(high->y, low->y);
	// Heading for the target
	EXPECT_NEAR(low->x / low->z, 60.0f / 131.0f, 0.001f);
}

// Out of reach (too far for the speed), straight up, or no speed: no shot
TEST(ShootingGalleryFiringTest, NoArcIsNoShot) {
	EXPECT_FALSE(ShootingGalleryComponent::BallisticVelocity(NiPoint3Constant::ZERO, NiPoint3(500.0f, 0.0f, 0.0f), 20.0f, 57.0f, false));
	EXPECT_FALSE(ShootingGalleryComponent::BallisticVelocity(NiPoint3Constant::ZERO, NiPoint3(0.0f, 10.0f, 0.0f), 129.0f, 57.0f, false));
	EXPECT_FALSE(ShootingGalleryComponent::BallisticVelocity(NiPoint3Constant::ZERO, NiPoint3(10.0f, 0.0f, 0.0f), 0.0f, 57.0f, false));
}

// The message: the shot leaves the muzzle offset turned to the aim, at the cannon's velocity
TEST_F(ShootingGalleryTest, CalculateFiringParametersAimsFromTheMuzzle) {
	WorldConfig config;
	config.peGravityValue = 57.0f;
	Game::zoneManager->_setWorldConfig(config);
	Entity cannon(288300744895891889, info);
	auto* const shootingGallery = cannon.AddComponent<ShootingGalleryComponent>(-1);
	GameMessages::SetShootingGalleryParams params;
	params.projectileVelocity = 129.0f;
	params.muzzlePosOffset = NiPoint3(0.0f, 4.3f, 9.0f);
	cannon.HandleMsg(params);
	// Aimed along +x: the muzzle's forward 9 goes along x
	shootingGallery->SetAim(0.0f, NiPoint3(1.0f, 0.0f, 0.0f), NiPoint3(0.0f, 4.3f, 9.0f));

	GameMessages::CalculateFiringParameters firing;
	firing.targetPos = NiPoint3(120.0f, -5.0f, 30.0f);
	ASSERT_TRUE(cannon.HandleMsg(firing));
	EXPECT_NEAR(firing.outSpawnPos.x, 9.0f, 0.001f);
	EXPECT_NEAR(firing.outSpawnPos.y, 4.3f, 0.001f);
	EXPECT_NEAR(firing.outSpawnPos.z, 0.0f, 0.001f);
	EXPECT_NEAR(firing.outVelVector.Length(), 129.0f, 0.01f);
	EXPECT_NE(firing.outVelVector.x, 0.0f);
	EXPECT_NE(firing.outVelVector.y, 0.0f);
	EXPECT_NE(firing.outVelVector.z, 0.0f);

	// Out of reach: 0, 0, 0
	firing.targetPos = NiPoint3(100000.0f, 0.0f, 0.0f);
	ASSERT_TRUE(cannon.HandleMsg(firing));
	EXPECT_EQ(firing.outVelVector, NiPoint3Constant::ZERO);
}

// onShootingGalleryFire: a shot the cannon can't reach (CalculateFiringParameters gives 0, 0, 0) is not counted
TEST_F(ShootingGalleryTest, OnlyReachableShotsAreCounted) {
	WorldConfig config;
	config.peGravityValue = 57.0f;
	Game::zoneManager->_setWorldConfig(config);
	Entity cannon(288300744895900203, info);
	cannon.AddComponent<ShootingGalleryComponent>(-1);
	GameMessages::SetShootingGalleryParams params;
	params.projectileVelocity = 129.0f;
	params.muzzlePosOffset = NiPoint3(0.0f, 4.3f, 9.0f);
	cannon.HandleMsg(params);
	SGCannon script;
	auto& state = script.GetState(&cannon);
	state.m_shotsFired = 0;

	GameMessages::ShootingGalleryFire near;
	near.target = cannon.GetObjectID();
	near.targetPos = NiPoint3(40.0f, -3.0f, 120.0f);
	GameMessages::ShootingGalleryFireEvent nearShot(near);
	script.OnShootingGalleryFire(cannon, nearShot);
	EXPECT_EQ(state.m_shotsFired, 1);

	GameMessages::ShootingGalleryFire far;
	far.target = cannon.GetObjectID();
	far.targetPos = NiPoint3(100000.0f, 0.0f, 0.0f);
	GameMessages::ShootingGalleryFireEvent farShot(far);
	script.OnShootingGalleryFire(cannon, farShot);
	EXPECT_EQ(state.m_shotsFired, 1);
}
