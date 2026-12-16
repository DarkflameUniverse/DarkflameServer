// What an object's components do when the object is told of a collision, a proximity change, a finished timer, a use or
// a fired event: each component reacts to the message itself (the client registers each at its Startup), and the order
// the reactions run in is the order they always ran in: the script first, then the components in the order they were
// made, the level's trigger (made after them all) last. A use runs the trigger's INTERACT before the script.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BaseCombatAIComponent.h"
#include "BouncerComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDMissionTasksTable.h"
#include "CDMissionsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "LUTriggers.h"
#include "MissionMessages.h"
#include "MissionComponent.h"
#include "Mission.h"
#include "ObjectMessages.h"
#include "02_server/Map/General/PoiMission.h"
#include "ProximityMonitorComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "SwitchComponent.h"
#include "TriggerComponent.h"
#include "dZoneManager.h"
#include "eMissionTaskType.h"
#include "eTriggerCommandType.h"
#include "eTriggerEventType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

// The vanity NPCs' talk setup (a plain function of VanityUtilities.cpp)
void SetupNPCTalk(Entity* npc);

namespace {
	// Records, for each message it hears, whether the object's trigger was still enabled: a trigger command that
	// disables the trigger, run for the same message, shows which ran first
	class OrderProbe final : public CppScripts::Script {
	public:
		TriggerComponent* trigger{};
		std::vector<std::string> heard;
		std::vector<bool> enabledWhenHeard;
		int32_t switchActive = -1;
		SwitchComponent* switchComponent{};

		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&OrderProbe::OnPhantom>();
			registrar.Register<&OrderProbe::OnOffPhantom>();
			registrar.Register<&OrderProbe::OnTimerDone>();
			registrar.Register<&OrderProbe::OnUse>();
			registrar.Register<&OrderProbe::OnProximity>();
		}
		void Note(const std::string& what) {
			heard.push_back(what);
			enabledWhenHeard.push_back(trigger && trigger->GetTrigger()->enabled);
			if (switchComponent) switchActive = switchComponent->GetActive();
		}
		void OnPhantom(Entity* self, GameMessages::CollisionPhantom& msg) { Note("phantom"); }
		void OnOffPhantom(Entity* self, GameMessages::OffCollisionPhantom& msg) { Note("leave"); }
		void OnTimerDone(Entity* self, GameMessages::TimerDone& msg) { Note("timer " + msg.name); }
		void OnUse(Entity* self, GameMessages::RequestUseEvent& event) { Note("use"); }
		void OnProximity(Entity* self, GameMessages::ProximityUpdate& msg) { Note("proximity " + msg.name + " " + msg.status); }
	};
}

class ComponentDispatchTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER = 0x0000400000000041LL;
	static constexpr LWOOBJID OBJECT = 0x0000400000000040LL;
	static constexpr uint32_t POI_MISSION = 9300;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> object;
	OrderProbe script;
	LUTriggers::Command disable{ eTriggerCommandType::TOGGLE_TRIGGER, "self", "", "0" };
	std::vector<LUTriggers::Event*> events;
	TriggerComponent* trigger{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		for (const auto* table : {
			"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + ";");
		}
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());
		AddAlive(*player, 1);
		info.lot = 999;
		other = std::make_unique<Entity>(OTHER, info);
		AddAlive(*other, 1);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(other.get());
	}

	void TearDown() override {
		for (auto* const event : events) delete event;
		Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(OTHER);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		object.reset();
		other.reset();
		player.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().clear();
		TearDownDependencies();
	}

	// A living thing of a faction (one with no health counts as dead)
	static void AddAlive(Entity& entity, const int32_t faction) {
		auto* const destroyable = entity.AddComponent<DestroyableComponent>(-1);
		destroyable->AddFactionNoLookup(faction);
		destroyable->SetMaxHealth(5.0f);
		destroyable->SetHealth(5);
	}

	// A started object (every component made after it starts at once, in the order they are added)
	Entity& Make() {
		object = std::make_unique<Entity>(OBJECT, info);
		object->Initialize();
		Game::entityManager->_addEntity(object.get());
		return *object;
	}

	void AddScript() {
		object->AddComponent<ScriptComponent>(-1)->SetScript(&script);
	}

	// The level's trigger, last: its `event` runs the disabling command
	void AddTrigger(const eTriggerEventType event) {
		trigger = object->AddComponent<TriggerComponent>(-1, "0:0");
		auto* const luTrigger = trigger->GetTrigger();
		luTrigger->enabled = true;
		luTrigger->events.clear();
		events.push_back(new LUTriggers::Event{ event, { &disable } });
		luTrigger->events.push_back(events.back());
		script.trigger = trigger;
	}

	bool TriggerEnabled() const { return trigger->GetTrigger()->enabled; }
};

// The script hears a thing enter before the trigger's ENTER runs; a thing leaving, the same with EXIT
TEST_F(ComponentDispatchTests, ThePhantomEntersTheScriptBeforeTheTrigger) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::ENTER);
	object->OnCollisionPhantom(OTHER);
	EXPECT_EQ(script.heard, std::vector<std::string>{ "phantom" });
	EXPECT_EQ(script.enabledWhenHeard, std::vector<bool>{ true });
	EXPECT_FALSE(TriggerEnabled());
}

TEST_F(ComponentDispatchTests, ThePhantomLeavesTheScriptBeforeTheTrigger) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::EXIT);
	object->OnCollisionLeavePhantom(OTHER);
	EXPECT_EQ(script.heard, std::vector<std::string>{ "leave" });
	EXPECT_EQ(script.enabledWhenHeard, std::vector<bool>{ true });
	EXPECT_FALSE(TriggerEnabled());
}

// An ENTER trigger does not run on a leave and an EXIT trigger not on an enter
TEST_F(ComponentDispatchTests, TheTriggerRunsOnlyItsOwnPhantomEvent) {
	Make();
	AddTrigger(eTriggerEventType::EXIT);
	object->OnCollisionPhantom(OTHER);
	EXPECT_TRUE(TriggerEnabled());
	object->OnCollisionLeavePhantom(OTHER);
	EXPECT_FALSE(TriggerEnabled());
}

// An object that is not in the world is not collided with
TEST_F(ComponentDispatchTests, AnUnknownObjectCollidesWithNothing) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::ENTER);
	object->OnCollisionPhantom(OTHER + 100);
	object->OnCollisionLeavePhantom(OTHER + 100);
	EXPECT_TRUE(script.heard.empty());
	EXPECT_TRUE(TriggerEnabled());
}

// The callbacks the object's script added run on each enter
TEST_F(ComponentDispatchTests, PhantomCallbacksRunOnEnter) {
	Make();
	std::vector<Entity*> entered;
	object->AddCollisionPhantomCallback([&entered](Entity* target) { entered.push_back(target); });
	object->OnCollisionPhantom(OTHER);
	object->OnCollisionPhantom(PLAYER);
	EXPECT_EQ(entered, (std::vector<Entity*>{ other.get(), player.get() }));
}

// A pressure switch is pressed while a user of its faction is in its volume and let go when they leave
TEST_F(ComponentDispatchTests, TheSwitchTakesThePhantomEnterAndLeave) {
	Make();
	object->SetVar<std::u16string>(u"respond_to_faction", u"1");
	object->SetVar<bool>(u"is_pressure_switch", true);
	object->SetVar<bool>(u"is_timed_switch", false);
	object->SetVar<uint32_t>(u"switch_users_required", 1);
	auto* const switchComponent = object->AddComponent<SwitchComponent>(-1);
	EXPECT_FALSE(switchComponent->GetActive());
	object->OnCollisionPhantom(OTHER);
	EXPECT_TRUE(switchComponent->GetActive());
	object->OnCollisionLeavePhantom(OTHER);
	EXPECT_FALSE(switchComponent->GetActive());
}

// A switch of another faction is not pressed
TEST_F(ComponentDispatchTests, TheSwitchIgnoresOtherFactions) {
	Make();
	object->SetVar<std::u16string>(u"respond_to_faction", u"2");
	object->SetVar<bool>(u"is_pressure_switch", true);
	auto* const switchComponent = object->AddComponent<SwitchComponent>(-1);
	object->OnCollisionPhantom(OTHER);
	EXPECT_FALSE(switchComponent->GetActive());
}

// The script runs before the switch, and the switch before the trigger
TEST_F(ComponentDispatchTests, TheSwitchIsPressedAfterTheScriptHearsIt) {
	Make();
	object->SetVar<std::u16string>(u"respond_to_faction", u"1");
	object->SetVar<bool>(u"is_pressure_switch", true);
	AddScript();
	script.switchComponent = object->AddComponent<SwitchComponent>(-1);
	AddTrigger(eTriggerEventType::ENTER);
	object->OnCollisionPhantom(OTHER);
	EXPECT_EQ(script.switchActive, 0);
	EXPECT_TRUE(script.switchComponent->GetActive());
	EXPECT_FALSE(TriggerEnabled());
}

// The players a bouncer's volume holds, in the order they entered; things that are no player are not
TEST_F(ComponentDispatchTests, TheBouncerKeepsThePlayersInItsVolume) {
	Make();
	auto* const bouncer = object->AddComponent<BouncerComponent>(-1);
	object->OnCollisionPhantom(OTHER);
	EXPECT_TRUE(bouncer->GetPlayersInVolume().empty());
	object->OnCollisionPhantom(PLAYER);
	object->OnCollisionPhantom(PLAYER);
	EXPECT_EQ(bouncer->GetPlayersInVolume(), std::vector<LWOOBJID>{ PLAYER });
	object->OnCollisionLeavePhantom(PLAYER);
	EXPECT_TRUE(bouncer->GetPlayersInVolume().empty());
}

// The enemies in a fighter's volume are its targets: only enemies, each once, none that is dead, none that has gone
class PhantomTargetsTests : public ComponentDispatchTests {
protected:
	DestroyableComponent* enemyDestroyable{};
	BaseCombatAIComponent* combat{};

	std::vector<LWOOBJID> Targets() { return combat->GetTargetsInPhantom(); }

	void SetUp() override {
		ComponentDispatchTests::SetUp();
		Make();
		object->AddComponent<DestroyableComponent>(-1)->AddEnemyFaction(1);
		combat = object->AddComponent<BaseCombatAIComponent>(-1);
		enemyDestroyable = other->GetComponent<DestroyableComponent>();
	}
};

// No BaseCombatAIComponent row: the client's defaults (hard tether 50, soft 25, aggro 30, both speeds 15)
TEST_F(PhantomTargetsTests, NoRowGetsTheClientsDefaults) {
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, "
		"softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL);");
	combat->LoadDataFromTemplate();
	EXPECT_FLOAT_EQ(combat->GetHardTetherRadius(), 50.0f);
	EXPECT_FLOAT_EQ(combat->GetSoftTetherRadius(), 25.0f);
	EXPECT_FLOAT_EQ(combat->GetAggroRadius(), 30.0f);
	EXPECT_FLOAT_EQ(combat->GetPursuitSpeed(), 15.0f);
	EXPECT_FLOAT_EQ(combat->GetTetherSpeed(), 15.0f);
	EXPECT_FLOAT_EQ(BaseCombatAIComponent::TetherSpeedOf(-1), 15.0f);
}

// A script's SetTetherPoint moves the leash point; a radius above 0 becomes the hard tether radius, 0 keeps it
TEST_F(PhantomTargetsTests, SetTetherPointMovesTheLeash) {
	const auto radius = combat->GetHardTetherRadius();
	GameMessages::SetTetherPoint msg;
	msg.target = OBJECT;
	msg.tetherPt = NiPoint3(4.0f, 5.0f, 6.0f);
	msg.radius = 0.0f;
	EXPECT_TRUE(object->HandleMsg(msg));
	EXPECT_EQ(combat->GetStartPosition(), NiPoint3(4.0f, 5.0f, 6.0f));
	EXPECT_FLOAT_EQ(combat->GetHardTetherRadius(), radius);
	msg.tetherPt = NiPoint3(1.0f, 0.0f, 0.0f);
	msg.radius = 12.0f;
	EXPECT_TRUE(object->HandleMsg(msg));
	EXPECT_EQ(combat->GetStartPosition(), NiPoint3(1.0f, 0.0f, 0.0f));
	EXPECT_FLOAT_EQ(combat->GetHardTetherRadius(), 12.0f);
}

TEST_F(PhantomTargetsTests, OnlyEnemiesAreTargets) {
	object->OnCollisionPhantom(OTHER);
	object->OnCollisionPhantom(OTHER);
	EXPECT_EQ(Targets(), std::vector<LWOOBJID>{ OTHER });
	// A thing of a faction that is nobody's enemy is in the volume but is no target
	Entity neutral(OTHER + 1, info);
	AddAlive(neutral, 5);
	Game::entityManager->_addEntity(&neutral);
	object->OnCollisionPhantom(OTHER + 1);
	EXPECT_EQ(Targets(), std::vector<LWOOBJID>{ OTHER });
	Game::entityManager->_removeEntity(OTHER + 1);
}

TEST_F(PhantomTargetsTests, LeavingEndsTheTarget) {
	object->OnCollisionPhantom(OTHER);
	object->OnCollisionLeavePhantom(OTHER);
	EXPECT_TRUE(Targets().empty());
}

TEST_F(PhantomTargetsTests, ADeadOneIsNeverAdded) {
	enemyDestroyable->SetHealth(0);
	object->OnCollisionPhantom(OTHER);
	enemyDestroyable->SetHealth(5);
	EXPECT_TRUE(Targets().empty());
}

TEST_F(PhantomTargetsTests, ThoseThatLeftTheWorldAreForgotten) {
	object->OnCollisionPhantom(OTHER);
	ASSERT_EQ(Targets().size(), 1u);
	Game::entityManager->_removeEntity(OTHER);
	EXPECT_TRUE(Targets().empty());
	Game::entityManager->_addEntity(other.get());
	// The list was cleaned: it does not come back with the object
	EXPECT_TRUE(Targets().empty());
}

// An object without combat AI keeps no targets (nothing to keep them)
TEST_F(ComponentDispatchTests, AnObjectWithoutCombatAIHasNoTargets) {
	Make();
	object->OnCollisionPhantom(OTHER);
	EXPECT_EQ(object->GetComponent<BaseCombatAIComponent>(), nullptr);
}

// The points of interest: an object with a POI (its level config) and the point of interest script counts as explored
// for whoever enters it
class PoiTests : public ComponentDispatchTests {
protected:
	MissionComponent* missions{};
	PoiMission poiScript;

	void SetUp() override {
		ComponentDispatchTests::SetUp();
		CDMissions row{};
		row.id = POI_MISSION;
		row.isMission = true;
		row.cooldownTime = -1;
		CDClientManager::GetEntriesMutable<CDMissionsTable>().push_back(row);
		CDMissionTasks task{};
		task.id = POI_MISSION;
		task.taskType = static_cast<uint32_t>(eMissionTaskType::EXPLORE);
		task.targetGroup = "poiOne";
		task.targetValue = 1;
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);
		missions = player->AddComponent<MissionComponent>(-1);
		missions->AcceptMission(POI_MISSION, true);
	}

	uint32_t Progress() const {
		const auto* const mission = missions->GetMission(POI_MISSION);
		return mission ? mission->GetTasks()[0]->GetProgress() : 99;
	}
};

TEST_F(PoiTests, EnteringAPointOfInterestExploresIt) {
	Make();
	object->AddComponent<ScriptComponent>(-1)->SetScript(&poiScript);
	object->SetVar<std::u16string>(u"POI", u"poiOne");
	EXPECT_EQ(Progress(), 0u);
	object->OnCollisionPhantom(PLAYER);
	EXPECT_EQ(Progress(), 1u);
}

// The level's point of interest script is this one
TEST_F(PoiTests, TheLevelsPointOfInterestScriptIsFound) {
	Make();
	auto* const found = CppScripts::GetScript(object.get(), "scripts\\02_server\\Map\\General\\L_POI_MISSION.lua");
	EXPECT_NE(dynamic_cast<PoiMission*>(found), nullptr);
}

TEST_F(PoiTests, AnotherPointOfInterestDoesNotCount) {
	Make();
	object->AddComponent<ScriptComponent>(-1)->SetScript(&poiScript);
	object->SetVar<std::u16string>(u"POI", u"poiTwo");
	object->OnCollisionPhantom(PLAYER);
	EXPECT_EQ(Progress(), 0u);
}

TEST_F(PoiTests, AnObjectWithoutOneExploresNothing) {
	Make();
	object->AddComponent<ScriptComponent>(-1)->SetScript(&poiScript);
	object->OnCollisionPhantom(PLAYER);
	EXPECT_EQ(Progress(), 0u);
}

// The script runs before the trigger, as ever, when a timer ends
TEST_F(ComponentDispatchTests, ATimerEndsInTheScriptBeforeTheTrigger) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::TIMER_DONE);
	object->AddTimer("later", 1.0f);
	object->Update(0.0f); // the timer starts with the next update
	object->Update(0.5f);
	EXPECT_TRUE(script.heard.empty());
	EXPECT_TRUE(TriggerEnabled());
	object->Update(0.6f);
	EXPECT_EQ(script.heard, std::vector<std::string>{ "timer later" });
	EXPECT_EQ(script.enabledWhenHeard, std::vector<bool>{ true });
	EXPECT_FALSE(TriggerEnabled());
}

// A use runs the trigger's INTERACT first, then the script (the trigger is made last, but its use is first)
TEST_F(ComponentDispatchTests, AUseRunsTheTriggerBeforeTheScript) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::INTERACT);
	object->OnUse(player.get());
	EXPECT_EQ(script.heard, std::vector<std::string>{ "use" });
	EXPECT_EQ(script.enabledWhenHeard, std::vector<bool>{ false });
	EXPECT_FALSE(TriggerEnabled());
}

// The mission choice of a multi-interact use is the mission offer's alone: neither the trigger nor the script
TEST_F(ComponentDispatchTests, AMissionChoiceIsNotAUseForTheTriggerOrTheScript) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::INTERACT);
	GameMessages::RequestUse msg;
	msg.object = OBJECT;
	msg.bIsMultiInteractUse = true;
	msg.multiInteractType = 0;
	object->RequestUse(msg, *player);
	EXPECT_TRUE(script.heard.empty());
	EXPECT_TRUE(TriggerEnabled());
}

// The switch hears a use after the trigger and the script, and presses
TEST_F(ComponentDispatchTests, ASwitchIsUsedAfterTheTriggerAndTheScript) {
	Make();
	object->SetVar<std::u16string>(u"respond_to_faction", u"1");
	object->SetVar<bool>(u"is_pressure_switch", false);
	object->SetVar<bool>(u"is_timed_switch", false);
	AddScript();
	script.switchComponent = object->AddComponent<SwitchComponent>(-1);
	AddTrigger(eTriggerEventType::INTERACT);
	object->OnUse(player.get());
	EXPECT_EQ(script.switchActive, 0);
	EXPECT_EQ(script.enabledWhenHeard, std::vector<bool>{ false });
	EXPECT_TRUE(script.switchComponent->GetActive());
}

// The server's own FireEvent sets off the CUSTOM_EVENT trigger after the script has heard it; a client's does not
TEST_F(ComponentDispatchTests, AServersFireEventSetsOffTheCustomEventTrigger) {
	Make();
	AddScript();
	AddTrigger(eTriggerEventType::CUSTOM_EVENT);
	object->OnFireEventServerSide(player.get(), "go", 1, 2, 3, true);
	EXPECT_TRUE(TriggerEnabled());
	object->OnFireEventServerSide(player.get(), "go");
	EXPECT_FALSE(TriggerEnabled());
}

// The vanity NPCs: entering their talk radius starts a chat timer
TEST_F(ComponentDispatchTests, ANearbyPlayerMakesAVanityNpcTalk) {
	Make();
	object->AddComponent<ProximityMonitorComponent>(-1, -1, -1);
	object->SetVar<std::vector<std::string>>(u"chats", { "hello" });
	SetupNPCTalk(object.get());
	// A timer starts with the next update
	const auto talking = [this] { object->Update(0.0f); return object->HasTimer("talk"); };
	EXPECT_FALSE(talking());
	// Another radius is not the talk radius, and leaving it is no start
	object->OnCollisionProximity(PLAYER, "other", "ENTER");
	EXPECT_FALSE(talking());
	object->OnCollisionProximity(PLAYER, "talk", "LEAVE");
	EXPECT_FALSE(talking());
	object->OnCollisionProximity(PLAYER, "talk", "ENTER");
	EXPECT_TRUE(talking());
}

// The script hears proximity changes too
TEST_F(ComponentDispatchTests, TheScriptHearsProximityChanges) {
	Make();
	AddScript();
	object->OnCollisionProximity(PLAYER, "talk", "ENTER");
	EXPECT_EQ(script.heard, std::vector<std::string>{ "proximity talk ENTER" });
}

// A message's handlers run lowest order first, and in the order they were registered among equals
TEST_F(ComponentDispatchTests, HandlersRunInTheirOrder) {
	Make();
	std::string order;
	const auto add = [this, &order](const char tag, const MsgOrder at) {
		object->RegisterMsg(MessageType::Game::ON_HIT, [&order, tag](GameMessages::GameMsg&) { order += tag; return true; }, at);
	};
	add('a', MsgOrder::Normal);
	add('b', MsgOrder::Script);
	add('c', MsgOrder::Normal);
	add('d', MsgOrder::BeforeScript);
	add('e', MsgOrder::Script);
	GameMessages::OnHit hit;
	EXPECT_TRUE(object->HandleMsg(hit));
	EXPECT_EQ(order, "dbeac");
}

// A script that handles the use hears it once, however many times it is set
TEST_F(ComponentDispatchTests, AScriptHearsAUseOnceWhenItIsSetAgain) {
	Make();
	auto* const scriptComponent = object->AddComponent<ScriptComponent>(-1);
	scriptComponent->SetScript(&script);
	scriptComponent->SetScript(&script);
	scriptComponent->Startup();
	object->OnUse(player.get());
	EXPECT_EQ(script.heard, std::vector<std::string>{ "use" });
}
