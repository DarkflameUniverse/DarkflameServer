// The Castle Defense prototype's server scripts (scripts\TestAndExample\test_aaronB\L_CASTLE_DEFENSE_*_2_SERVER.lua)
#include "GameDependencies.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "CDClientDatabase.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "QuickBuildComponent.h"
#include "RollerComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "ZoneMessages.h"
#include "dZoneManager.h"
#include "eQuickBuildState.h"
#include "ai/MINIGAME/CastleDefense/CastleDefenseCannonServer.h"
#include "ai/MINIGAME/CastleDefense/CastleDefenseServer.h"
#include "ai/MINIGAME/CastleDefense/CastleDefenseWallServer.h"

#include <gtest/gtest.h>

#include <algorithm>

#include <memory>
#include <string>
#include <vector>

using namespace GameMessageTestUtils;

namespace {
	constexpr const char* ZoneScript = "scripts\\TestAndExample\\test_aaronB\\L_CASTLE_DEFENSE_TST_2_SERVER.lua";
	constexpr const char* WallScript = "scripts\\TestAndExample\\test_aaronB\\L_CASTLE_DEFENSE_WALL_2_SERVER.lua";
	constexpr const char* CannonScript = "scripts\\TestAndExample\\test_aaronB\\L_CASTLE_DEFENSE_CANNON_2_SERVER.lua";
}

class CastleDefenseScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		// The objects are made from an empty CDClient: no components of their own
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		zone = Make(14231, &zoneScript);
		Game::zoneManager->_setZoneControlObject(zone);
	}

	void TearDown() override {
		Game::zoneManager->_setZoneControlObject(nullptr);
		TearDownDependencies();
	}

	LWOOBJID nextID = 288300744895930000;
	CastleDefenseServer zoneScript;
	CastleDefenseWallServer wallScript;
	CastleDefenseCannonServer cannonScript;
	Entity* zone{};

	Entity* Make(const LOT lot, CppScripts::Script* script, const NiPoint3& pos = NiPoint3Constant::ZERO) {
		auto objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = pos;
		auto* const entity = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, nextID++);
		if (script) entity->AddComponent<ScriptComponent>(-1, "", false)->SetScript(script);
		return entity;
	}

	Entity* MakePlayer() {
		auto* const player = Make(1, nullptr);
		auto* const destroyable = player->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxHealth(10);
		destroyable->SetHealth(3);
		return player;
	}

	// A wall of a team, built or not
	Entity* MakeWall(const int32_t team, const bool built, CppScripts::Script* script = nullptr) {
		auto* const wall = Make(17005, script);
		wall->AddToGroup("Team" + std::to_string(team));
		auto* const quickBuild = wall->AddComponent<QuickBuildComponent>(-1);
		quickBuild->SetState(built ? eQuickBuildState::COMPLETED : eQuickBuildState::OPEN);
		return wall;
	}

	void LoadPlayer(Entity* player, const int32_t team) {
		GameMessages::PlayerLoadedEvent loaded;
		loaded.target = zone->GetObjectID();
		loaded.sender = player;
		ScriptComponent::Forward(*zone, loaded);
		GameMessages::PlayerAddedToLocalTeam added;
		added.target = zone->GetObjectID();
		added.playerID = player->GetObjectID();
		added.iTeamID = team;
		zone->HandleMsg(added);
	}

	void FireEvent(Entity* target, Entity* sender, const std::string& args) {
		target->OnFireEventServerSide(sender, args);
	}

	// One step of an activity timer of the zone script
	void Tick(const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = "ActivityTimer_" + name;
		// The timer fires: the object's update takes it off, then the script hears of it
		zone->Update(0.0f);
		zone->CancelTimer(timer.name);
		zone->HandleMsg(timer);
	}

	// Whether the zone control object has the timer (new timers start on its next update)
	bool HasTimer(const std::string& name) {
		zone->Update(0.0f);
		return zone->HasTimer(name);
	}

	void Respond(Entity* player, const std::u16string& identifier, const int32_t button) {
		GameMessages::MessageBoxRespond respond;
		respond.target = zone->GetObjectID();
		respond.identifier = identifier;
		respond.iButton = button;
		GameMessages::MessageBoxRespondEvent event(respond);
		event.sender = player;
		ScriptComponent::Forward(*zone, event);
	}

	// Loads one player on team 1 and runs the start up to the game
	Entity* StartOneGame() {
		auto* const player = MakePlayer();
		LoadPlayer(player, 0);
		FireEvent(zone, player, "CheckPlayerCount");
		Tick("StartDelay");
		Tick("PlaySpawnSound");
		return player;
	}

	static std::vector<std::string> ClientEvents(const std::vector<CapturedPacket>& sent) {
		std::vector<std::string> events;
		for (const auto& msg : SentGameMessages<GameMessages::FireEventClientSide>(sent)) {
			events.push_back(GeneralUtils::UTF16ToWTF8(msg.args) + ":" + std::to_string(msg.param2));
		}
		return events;
	}
};

TEST_F(CastleDefenseScriptsTest, ScriptsAreRegistered) {
	EXPECT_NE(CppScripts::GetScript(zone, ZoneScript), CppScripts::GetInvalidScript());
	EXPECT_NE(CppScripts::GetScript(zone, WallScript), CppScripts::GetInvalidScript());
	EXPECT_NE(CppScripts::GetScript(zone, CannonScript), CppScripts::GetInvalidScript());
}

// The zone's player count is the match's
TEST_F(CastleDefenseScriptsTest, ZoneLoadedInfoSetsThePlayerCount) {
	GameMessages::ZoneLoadedInfo info;
	info.target = zone->GetObjectID();
	info.maxPlayersSoft = 4;
	zone->HandleMsg(info);
	EXPECT_EQ(zone->GetNetworkVar<int32_t>(u"NumberOfPlayers"), 4);
}

// A loaded player is healed and queued; their team puts them at Spawn<team>_<place>
TEST_F(CastleDefenseScriptsTest, PlayersSpawnAtTheirTeamsPoints) {
	auto* const spawn = Make(4945, nullptr, { 10.0f, 20.0f, 30.0f });
	spawn->AddToGroup("Spawn2_2");
	auto* const first = MakePlayer();
	auto* const second = MakePlayer();
	LoadPlayer(first, 1);
	EXPECT_EQ(first->GetComponent<DestroyableComponent>()->GetHealth(), 10);

	std::vector<CapturedPacket> sent;
	sent = Capture([&] { LoadPlayer(second, 1); });
	const auto teleports = SentGameMessages<GameMessages::Teleport>(sent);
	ASSERT_EQ(teleports.size(), 1u);
	EXPECT_EQ(teleports[0].target, second->GetObjectID());
	EXPECT_EQ(teleports[0].pos, spawn->GetPosition());
	EXPECT_TRUE(teleports[0].bSetRotation);

	const auto& game = zoneScript.GetGame(zone);
	EXPECT_EQ(game.teams[1], (std::vector<LWOOBJID>{ first->GetObjectID(), second->GetObjectID() }));
	EXPECT_EQ(game.queuedPlayers, (std::vector<LWOOBJID>{ first->GetObjectID(), second->GetObjectID() }));
}

// A team beyond the second gets its own list
TEST_F(CastleDefenseScriptsTest, AThirdTeamIsMadeWhenNeeded) {
	auto* const player = MakePlayer();
	LoadPlayer(player, 2);
	EXPECT_EQ(zoneScript.GetGame(zone).teams.size(), 3u);
}

// Once everyone expected is ready: the loading screen goes, 3 seconds, the countdown, 3 seconds, the war horn and the
// game, its scores every second
TEST_F(CastleDefenseScriptsTest, TheGameStartsWhenEveryoneIsReady) {
	zone->SetNetworkVar<int32_t>(u"NumberOfPlayers", 2);
	auto* const first = MakePlayer();
	auto* const second = MakePlayer();
	LoadPlayer(first, 0);
	FireEvent(zone, first, "CheckPlayerCount");
	EXPECT_FALSE(zone->GetNetworkVar<bool>(u"Pop_State"));
	LoadPlayer(second, 1);
	FireEvent(zone, second, "CheckPlayerCount");
	EXPECT_TRUE(zone->GetNetworkVar<bool>(u"Pop_State"));
	EXPECT_TRUE(HasTimer("ActivityTimer_StartDelay"));

	Tick("StartDelay");
	EXPECT_TRUE(zone->GetNetworkVar<bool>(u"Show_Countdown"));
	const auto sent = Capture([&] { Tick("PlaySpawnSound"); });
	EXPECT_EQ(SentGameMessages<GameMessages::PlayNDAudioEmitter>(sent).size(), 2u);
	EXPECT_EQ(ClientEvents(sent), (std::vector<std::string>{ "StartCD_UI:-1" }));
	EXPECT_TRUE(zone->GetNetworkVar<bool>(u"Start_Message"));
	EXPECT_TRUE(zone->GetVar<bool>(u"firstTimeDone"));
	EXPECT_TRUE(zoneScript.GetGame(zone).queuedPlayers.empty());
	EXPECT_TRUE(HasTimer("ActivityTimer_calculateScore"));
	EXPECT_TRUE(HasTimer("ActivityTimer_printScore"));
}

// Every second a team scores a point per built wall; the clients get each team's share of the limit
TEST_F(CastleDefenseScriptsTest, BuiltWallsScore) {
	StartOneGame();
	MakeWall(1, true);
	MakeWall(1, true);
	MakeWall(2, true);
	MakeWall(2, false);
	Tick("calculateScore");
	Tick("calculateScore");
	const auto& scores = zoneScript.GetGame(zone).teamScores;
	EXPECT_EQ(scores.at("Team1").score, 4);
	EXPECT_EQ(scores.at("Team2").score, 2);
	EXPECT_EQ(scores.at("Team1").limitPercent, 1); // ceil(100 * 4 / 3960)

	auto& game = zoneScript.GetGame(zone);
	game.teamScores["Team1"] = { 1980, 50 };
	const auto sent = Capture([&] { Tick("printScore"); });
	EXPECT_EQ(ClientEvents(sent), (std::vector<std::string>{ "Team1:50", "Team2:1" }));
}

// Reaching the limit wins: everyone is asked to play again, and the 30 second countdown starts
TEST_F(CastleDefenseScriptsTest, ATeamAtTheLimitWins) {
	auto* const player = StartOneGame();
	MakeWall(1, true);
	MakeWall(1, true);
	auto& game = zoneScript.GetGame(zone);
	game.teamScores["Team1"] = { CastleDefenseServer::ScoreLimit - 2, 100 - 1 };
	game.superShots[player->GetObjectID()] = 3;
	const auto sent = Capture([&] { Tick("calculateScore"); });
	const auto boxes = SentGameMessages<GameMessages::DisplayMessageBox>(sent);
	ASSERT_EQ(boxes.size(), 1u);
	EXPECT_EQ(boxes[0].target, player->GetObjectID());
	EXPECT_TRUE(boxes[0].bShow);
	EXPECT_EQ(boxes[0].text, u"Team1 WINS!!!  Play Again?");
	EXPECT_EQ(boxes[0].identifier, u"Win_Window");
	EXPECT_EQ(boxes[0].callbackClient, zone->GetObjectID());
	EXPECT_TRUE(game.gameOver);
	EXPECT_TRUE(game.superShots.empty());
	EXPECT_EQ(zone->GetVar<int32_t>(u"tCountdown"), 30);
	EXPECT_FALSE(HasTimer("ActivityTimer_calculateScore"));
	EXPECT_TRUE(HasTimer("ActivityTimer_printTimeCountdown"));
}

TEST_F(CastleDefenseScriptsTest, BothAtTheLimitIsATie) {
	StartOneGame();
	MakeWall(1, true);
	MakeWall(2, true);
	auto& game = zoneScript.GetGame(zone);
	game.teamScores["Team1"] = { CastleDefenseServer::ScoreLimit, 100 };
	game.teamScores["Team2"] = { CastleDefenseServer::ScoreLimit, 100 };
	const auto sent = Capture([&] { Tick("calculateScore"); });
	const auto boxes = SentGameMessages<GameMessages::DisplayMessageBox>(sent);
	ASSERT_EQ(boxes.size(), 1u);
	EXPECT_EQ(boxes[0].text, u"TIE!!!  Play Again?");
}

// Playing again: the knocked down walls stand again, the player is queued, resurrected and put back at their point
TEST_F(CastleDefenseScriptsTest, PlayingAgainRebuildsTheWalls) {
	auto* const player = StartOneGame();
	auto* const down = MakeWall(1, false, &wallScript);
	auto* const standing = MakeWall(1, true, &wallScript);
	auto& game = zoneScript.GetGame(zone);
	game.teamScores["Team1"] = { CastleDefenseServer::ScoreLimit, 100 };
	Tick("calculateScore");
	ASSERT_TRUE(game.gameOver);

	const auto sent = Capture([&] { Respond(player, u"Win_Window", 1); });
	EXPECT_EQ(down->GetComponent<QuickBuildComponent>()->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_EQ(standing->GetComponent<QuickBuildComponent>()->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_TRUE(game.teamScores.empty());
	EXPECT_EQ(game.queuedPlayers, (std::vector<LWOOBJID>{ player->GetObjectID() }));
	EXPECT_EQ(ClientEvents(sent), (std::vector<std::string>{ "StopCD_UI:-1", "Show_Startup:-1" }));
	// Only the wall that was down is told it was rebuilt
	EXPECT_EQ(SentGameMessages<GameMessages::RebuildNotifyState>(sent).size(), 1u);
}

// The countdown over, whoever has not answered goes into the next game: their box closes
TEST_F(CastleDefenseScriptsTest, TheCountdownPutsIdlePlayersIntoTheNextGame) {
	auto* const player = StartOneGame();
	MakeWall(1, true);
	zoneScript.GetGame(zone).teamScores["Team1"] = { CastleDefenseServer::ScoreLimit, 100 };
	Tick("calculateScore");

	std::vector<CapturedPacket> sent;
	for (int i = 0; i < CastleDefenseServer::WinCountdown - 1; i++) {
		const auto tick = Capture([&] { Tick("printTimeCountdown"); });
		sent.insert(sent.end(), tick.begin(), tick.end());
	}
	EXPECT_EQ(zone->GetVar<int32_t>(u"tCountdown"), 1);
	EXPECT_EQ(ClientEvents(sent).front(), "30:2");
	EXPECT_TRUE(zoneScript.GetGame(zone).queuedPlayers.empty());

	const auto last = Capture([&] { Tick("printTimeCountdown"); });
	EXPECT_EQ(zone->GetVar<int32_t>(u"tCountdown"), 0);
	EXPECT_FALSE(HasTimer("ActivityTimer_printTimeCountdown"));
	const auto boxes = SentGameMessages<GameMessages::DisplayMessageBox>(last);
	ASSERT_EQ(boxes.size(), 1u);
	EXPECT_FALSE(boxes[0].bShow);
	EXPECT_EQ(boxes[0].identifier, u"Win_Window");
	EXPECT_EQ(zoneScript.GetGame(zone).queuedPlayers, (std::vector<LWOOBJID>{ player->GetObjectID() }));
}

// The activity's close button asks whether to leave
TEST_F(CastleDefenseScriptsTest, TheCloseButtonAsksToExit) {
	auto* const player = MakePlayer();
	const auto sent = Capture([&] { Respond(player, u"ActivityCloseButtonPressed", -1); });
	const auto boxes = SentGameMessages<GameMessages::DisplayMessageBox>(sent);
	ASSERT_EQ(boxes.size(), 1u);
	EXPECT_EQ(boxes[0].identifier, u"Exit_Question");
	EXPECT_EQ(boxes[0].text, u"Are you sure you want to exit?");
	EXPECT_EQ(boxes[0].imageID, 1);
	EXPECT_TRUE(boxes[0].bShow);
}

// A player leaving: their UI stops, they are no longer counted or waited for
TEST_F(CastleDefenseScriptsTest, APlayerLeaving) {
	zone->SetNetworkVar<int32_t>(u"NumberOfPlayers", 2);
	auto* const first = MakePlayer();
	auto* const second = MakePlayer();
	LoadPlayer(first, 0);
	LoadPlayer(second, 1);
	GameMessages::PlayerExit exit;
	exit.target = zone->GetObjectID();
	exit.player = second;
	const auto sent = Capture([&] { zone->HandleMsg(exit); });
	EXPECT_EQ(ClientEvents(sent), (std::vector<std::string>{ "StopCD_UI:-1" }));
	EXPECT_EQ(zone->GetNetworkVar<int32_t>(u"NumberOfPlayers"), 1);
	EXPECT_EQ(zoneScript.GetGame(zone).players, (std::vector<LWOOBJID>{ first->GetObjectID() }));
	// One player expected, one queued: the game starts
	EXPECT_TRUE(zone->GetNetworkVar<bool>(u"Pop_State"));
}

// Each wall built counts toward the builder's super shot, five at most; a super shot sets it back to 0
TEST_F(CastleDefenseScriptsTest, SuperShotTable) {
	auto* const player = MakePlayer();
	for (int i = 0; i < 7; i++) FireEvent(zone, player, "incSuperShotTbl");
	EXPECT_EQ(zoneScript.GetSuperShotCount(zone, player->GetObjectID()), 5);
	FireEvent(zone, player, "resetSuperShotTbl");
	EXPECT_EQ(zoneScript.GetSuperShotCount(zone, player->GetObjectID()), 0);
	auto* const other = MakePlayer();
	FireEvent(zone, other, "resetSuperShotTbl");
	EXPECT_FALSE(zoneScript.GetGame(zone).superShots.contains(other->GetObjectID()));
}

// The wall's team group only from an integer team setting; the level's is text, so its groupID is what counts
TEST_F(CastleDefenseScriptsTest, WallJoinsItsTeamGroupOnlyFromANumber) {
	auto* const numbered = Make(17005, &wallScript);
	numbered->SetVar<int32_t>(u"team", 2);
	wallScript.OnStartup(numbered);
	EXPECT_NE(std::ranges::find(numbered->GetGroups(), "Team2"), numbered->GetGroups().end());

	auto* const text = Make(17010, &wallScript);
	text->SetVar<std::u16string>(u"team", u"1");
	wallScript.OnStartup(text);
	EXPECT_TRUE(text->GetGroups().empty());
	EXPECT_EQ(text->GetVar<int32_t>(u"maxHealth"), CastleDefenseWallServer::DefaultHealth);
}

// A wall built: the builder's super shot count goes up
TEST_F(CastleDefenseScriptsTest, BuildingAWallCountsTowardTheSuperShot) {
	auto* const player = MakePlayer();
	auto* const wall = MakeWall(1, false, &wallScript);
	wallScript.OnQuickBuildComplete(wall, player);
	wallScript.OnQuickBuildComplete(wall, player);
	EXPECT_EQ(zoneScript.GetSuperShotCount(zone, player->GetObjectID()), 2);
}

// A hit wall shows its damage (always hit5, as the original script), a destroyed one nothing
TEST_F(CastleDefenseScriptsTest, AHitWallShowsDamage) {
	auto* const wall = MakeWall(1, true, &wallScript);
	auto* const destroyable = wall->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(5);
	destroyable->SetHealth(4);
	GameMessages::HitOrHealResult hit;
	hit.target = wall->GetObjectID();
	hit.damage = 1;
	auto sent = Capture([&] { wall->HandleMsg(hit); });
	const auto stops = SentGameMessages<GameMessages::StopFXEffect>(sent);
	const auto plays = SentGameMessages<GameMessages::PlayFXEffect>(sent);
	ASSERT_EQ(stops.size(), 1u);
	EXPECT_EQ(stops[0].name, "fx");
	ASSERT_EQ(plays.size(), 1u);
	EXPECT_EQ(plays[0].name, "fx");
	EXPECT_EQ(plays[0].effectID, CastleDefenseWallServer::DamageEffectID);
	EXPECT_EQ(plays[0].effectType, u"hit5");

	destroyable->SetHealth(0);
	sent = Capture([&] { wall->HandleMsg(hit); });
	EXPECT_TRUE(SentGameMessages<GameMessages::PlayFXEffect>(sent).empty());
}

// The zone's Rebuild stands the wall up
TEST_F(CastleDefenseScriptsTest, RebuildStandsTheWallUp) {
	auto* const wall = MakeWall(1, false, &wallScript);
	FireEvent(wall, zone, "Rebuild");
	EXPECT_EQ(wall->GetComponent<QuickBuildComponent>()->GetState(), eQuickBuildState::COMPLETED);
	FireEvent(wall, zone, "Other");
	EXPECT_EQ(wall->GetComponent<QuickBuildComponent>()->GetState(), eQuickBuildState::COMPLETED);
}

// The catapult (LOT 16641): its launcher's settings, its player 12 behind it with a 78 degree camera
TEST_F(CastleDefenseScriptsTest, CatapultSetsItsLauncher) {
	auto* const catapult = Make(16641, &cannonScript);
	auto* const roller = catapult->AddComponent<RollerComponent>(1);
	cannonScript.OnStartup(catapult);
	EXPECT_EQ(roller->GetCameraFOV(), 78.0f);
	EXPECT_EQ(roller->GetPlayerPosOffset(), NiPoint3(0.0f, 0.0f, -12.0f));
	EXPECT_EQ(roller->GetCooldown(), 0.0f);
}

// The user's level: the super shot (2) once they built five walls since their last one, else the normal shot (1)
TEST_F(CastleDefenseScriptsTest, CatapultPicksTheSuperShotAtFiveWalls) {
	auto* const catapult = Make(16641, &cannonScript);
	auto* const player = MakePlayer();
	const auto level = [&] {
		GameMessages::GetActiveSkillLoadLevel msg;
		msg.target = catapult->GetObjectID();
		catapult->HandleMsg(msg);
		return msg.iLoadLevel;
	};
	catapult->OnUse(player);
	EXPECT_EQ(catapult->GetVar<LWOOBJID>(u"playerID"), player->GetObjectID());
	EXPECT_EQ(level(), CastleDefenseCannonServer::NormalLoadout);
	for (int i = 0; i < 4; i++) FireEvent(zone, player, "incSuperShotTbl");
	EXPECT_EQ(level(), CastleDefenseCannonServer::NormalLoadout);
	FireEvent(zone, player, "incSuperShotTbl");
	EXPECT_EQ(level(), CastleDefenseCannonServer::SuperLoadout);
	// Another player's count is theirs
	auto* const other = MakePlayer();
	catapult->OnUse(other);
	EXPECT_EQ(level(), CastleDefenseCannonServer::NormalLoadout);
}

// Firing (the client's superShotCheck) spends a full super shot, and only a full one
TEST_F(CastleDefenseScriptsTest, CatapultSpendsTheSuperShot) {
	auto* const catapult = Make(16641, &cannonScript);
	auto* const player = MakePlayer();
	for (int i = 0; i < 3; i++) FireEvent(zone, player, "incSuperShotTbl");
	const auto check = [&] {
		GameMessages::FireEventServerSide fire;
		fire.target = catapult->GetObjectID();
		fire.senderID = player->GetObjectID();
		fire.args = u"superShotCheck";
		GameMessages::FireEventServerSideEvent event(fire);
		event.sender = player;
		cannonScript.OnFireEventServerSide(catapult, event);
	};
	check();
	EXPECT_EQ(zoneScript.GetSuperShotCount(zone, player->GetObjectID()), 3);
	for (int i = 0; i < 2; i++) FireEvent(zone, player, "incSuperShotTbl");
	check();
	EXPECT_EQ(zoneScript.GetSuperShotCount(zone, player->GetObjectID()), 0);
}

// Without a Castle Defense zone control object the catapult fires the normal shot
TEST_F(CastleDefenseScriptsTest, CatapultWithoutTheGame) {
	Game::zoneManager->_setZoneControlObject(nullptr);
	EXPECT_EQ(CastleDefenseCannonServer::GetSuperShotCount(0x1000000000000001LL), 0);
	Game::zoneManager->_setZoneControlObject(zone);
}
