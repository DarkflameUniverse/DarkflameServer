// Lua scripts and game messages: timers, callbacks with message tables, messages sent as object methods
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <fstream>
#include <ranges>

#include "Character.h"
#include "CDClientDatabase.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "EffectsMessages.h"
#include "eStateChangeType.h"
#include "eTerminateType.h"
#include "InventoryMessages.h"
#include "Entity.h"
#include "WorldConfig.h"
#include "dZoneManager.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "RacingMessages.h"
#include "PropertyMessages.h"
#include "ProjectilePhysicsComponent.h"
#include "RocketLaunchpadControlComponent.h"
#include "ZoneMessages.h"
#include "CDCurrencyTableTable.h"
#include "MovementAIComponent.h"
#include "CombatMessages.h"
#include "MissionMessages.h"
#include "ObjectMessages.h"
#include "SoundTriggerComponent.h"
#include "FactionTriggerComponent.h"
#include "Spawner.h"
#include "SpawnerMessages.h"
#include "dZoneManager.h"
#include "Zone.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"
#include "ScriptComponent.h"
#include "SimplePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "RenderComponent.h"
#include "ProximityMonitorComponent.h"
#include "ScriptedActivityComponent.h"
#include "ShootingGalleryComponent.h"
#include "PetComponent.h"
#include "PetControlComponent.h"
#include "PetMessages.h"
#include "PhantomPhysicsComponent.h"
#include "HavokVehiclePhysicsComponent.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "eCinematicEvent.h"
#include "eControlScheme.h"
#include "ePhysicsEffectType.h"
#include "TriggerComponent.h"
#include "eCyclingMode.h"
#include "TeamsComponent.h"
#include "BuffComponent.h"
#include "eItemType.h"
#include "CDItemComponentTable.h"
#include "dpEntity.h"
#include "dpWorld.h"
#include "GameDatabase/TestSQL/TestSQLDatabase.h"
#include "SkillComponent.h"
#include "CDSkillBehaviorTable.h"
#include "CDBehaviorTemplateTable.h"
#include "CDBehaviorParameterTable.h"
#include "CDObjectSkillsTable.h"
#include "ActivityMessages.h"
#include "ScriptMessages.h"
#include "PlayerMessages.h"
#include "ControllablePhysicsComponent.h"
#include "BaseCombatAIComponent.h"
#include "QuickBuildMessages.h"
#include "ZoneMessages.h"
#include "BuildingMessages.h"
#include "Lua/LuaEngine.h"
#include "Lua/LuaMessages.h"
#include "Lua/LuaMissing.h"
#include "eMissionState.h"
#include "MissionComponent.h"
#include "Mission.h"
#include "CDMissionsTable.h"
#include "Lua/LuaObject.h"
#include "Lua/LuaScript.h"
#include "Lua/LuaVM.h"
#include "../TestTempDir.h"
#include "../PacketTestUtils.h"
#include "../dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	void WriteFile(const std::filesystem::path& path, const std::string& text) {
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}
}

class LuaMessageTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000060LL;
	static constexpr LWOOBJID OBJECT = 0x1000000000000061LL;
	static constexpr LWOOBJID OTHER = 0x1000000000000062LL;
	TestTempDir dir{ "lua_messages" };
	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> object;
	std::unique_ptr<Entity> other;

	void SetUp() override {
		SetUpDependencies();
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		info.lot = 4321;
		object = std::make_unique<Entity>(OBJECT, info);
		other = std::make_unique<Entity>(OTHER, info);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(object.get());
		Game::entityManager->_addEntity(other.get());
	}

	void TearDown() override {
		Lua::Engine::Configure({});
		for (const auto id : { PLAYER, OBJECT, OTHER }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		player.reset();
		object.reset();
		other.reset();
		character.reset();
		TearDownDependencies();
	}

	// Runs scripts\ai\DLU_TEST\<name>.lua on the object, as its script component would
	LuaScript* Attach(const std::string& name, const std::string& code) {
		WriteFile(dir / "ai/DLU_TEST" / (name + ".lua"), code);
		Lua::Engine::Settings settings;
		settings.scriptsDir = dir.Path();
		Lua::Engine::Configure(settings);
		auto* const script = dynamic_cast<LuaScript*>(CppScripts::GetScript(object.get(), "scripts\\ai\\DLU_TEST\\" + name + ".lua"));
		if (!script) return nullptr;
		object->AddComponent<ScriptComponent>(-1)->SetScript(script);
		return script;
	}

	// Calls fn(self) defined by code in the script's state
	bool Call(LuaScript& script, const std::string& code) {
		auto* const vm = script.GetVM();
		std::string error;
		if (!vm->Load("local self = ...\n" + code, "call", error)) return false;
		Lua::Object::Push(vm->State(), object.get());
		const bool ok = vm->Call(1, 0, error);
		EXPECT_TRUE(ok) << error;
		return ok;
	}
};

TEST_F(LuaMessageTests, TimerFiresOnTimerDone) {
	auto* const script = Attach("L_Timer", R"(
function onStartup(self)
	GAMEOBJ:GetTimer():AddTimerWithCancel(1.0, "tick", self)
	GAMEOBJ:GetTimer():AddTimerWithCancel(1.0, "cancelled", self)
end
function onTimerDone(self, msg)
	self:SetVar("fired", (self:GetVar("fired") or "") .. msg.name .. ";")
end
)");
	ASSERT_NE(script, nullptr);
	auto* const component = object->GetComponent<ScriptComponent>();
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::TIMER_DONE));
	EXPECT_FALSE(component->HandlesMessage(MessageType::Game::COLLISION_PHANTOM));
	script->OnStartup(object.get());
	object->Update(0.0f);
	ASSERT_TRUE(Call(*script, "GAMEOBJ:GetTimer():CancelTimer('cancelled', self)"));
	object->Update(0.5f);
	EXPECT_FALSE(object->HasVar(u"fired"));
	object->Update(0.6f);
	EXPECT_EQ(object->GetVar<std::u16string>(u"fired"), u"tick;");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
}

TEST_F(LuaMessageTests, CancelAllTimersAndTimersOnMissingObjects) {
	auto* const script = Attach("L_TimerCancel", R"(
function onTimerDone(self, msg)
	self:SetVar("fired", true)
end
)");
	ASSERT_NE(script, nullptr);
	ASSERT_TRUE(Call(*script, R"(
GAMEOBJ:GetTimer():AddTimerWithCancel(0.1, "a", self)
GAMEOBJ:GetTimer():CancelAllTimers(self)
GAMEOBJ:GetTimer():AddTimerWithCancel(0.1, "b", GAMEOBJ:GetObjectByID("1152921504606847999"))
)"));
	object->Update(0.0f);
	object->Update(1.0f);
	EXPECT_FALSE(object->HasVar(u"fired"));
}

// A timer on an object that is gone never reaches Lua: the object's timers go with it
TEST_F(LuaMessageTests, TimerOnDeletedObjectNeverCallsLua) {
	auto* const script = Attach("L_TimerGone", "function onTimerDone(self, msg) hits = (hits or 0) + 1 end\n");
	ASSERT_NE(script, nullptr);
	ASSERT_TRUE(Call(*script, "GAMEOBJ:GetTimer():AddTimerWithCancel(0.1, 'a', self)"));
	Game::entityManager->_removeEntity(OBJECT);
	object.reset();
	object = std::make_unique<Entity>(OBJECT, info);
	Game::entityManager->_addEntity(object.get());
	object->Update(0.0f);
	object->Update(1.0f);
	auto* const L = script->GetVM()->State();
	lua_getglobal(L, "hits");
	EXPECT_TRUE(lua_isnil(L, -1));
	lua_pop(L, 1);
}

TEST_F(LuaMessageTests, CollisionPhantomGivesTheOtherObject) {
	auto* const script = Attach("L_Phantom", R"(
function onCollisionPhantom(self, msg)
	self:SetVar("entered", msg.objectID)
	self:SetVar("isOther", msg.objectID == GAMEOBJ:GetObjectByID(msg.objectID:GetID()))
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::CollisionPhantom msg;
	msg.other = other.get();
	EXPECT_TRUE(object->HandleMsg(msg));
	EXPECT_EQ(object->GetVar<LWOOBJID>(u"entered"), OTHER);
	EXPECT_TRUE(object->GetVar<bool>(u"isOther"));
}

// self:PlayFXEffect{...} sends the same bytes as the struct filled in C++, and reads back to the Lua values
TEST_F(LuaMessageTests, PlayFXEffectBytesMatchTheStruct) {
	auto* const script = Attach("L_Effect", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(self:PlayFXEffect{ name = "febuildpop", effectID = 105, effectType = "create", priority = 0.5, secondary = GAMEOBJ:GetObjectByID("1152921504606847074") })");
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_TRUE(sent[0].broadcast);

	GameMessages::PlayFXEffect expected;
	expected.target = OBJECT;
	expected.name = "febuildpop";
	expected.effectID = 105;
	expected.effectType = u"create";
	expected.priority = 0.5f;
	expected.secondary = OTHER;
	EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));

	const auto read = SentGameMessages<GameMessages::PlayFXEffect>(sent);
	ASSERT_EQ(read.size(), 1u);
	EXPECT_EQ(read[0].name, "febuildpop");
	EXPECT_EQ(read[0].effectID, 105);
	EXPECT_EQ(read[0].effectType, u"create");
	EXPECT_FLOAT_EQ(read[0].scale, 1.0f);
}

// rerouteID sends to that player's client only; ignoreID to everyone else
TEST_F(LuaMessageTests, RerouteAndIgnore) {
	auto* const script = Attach("L_Route", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto rerouted = PacketTestUtils::Capture([&] {
		Call(*script, "self:PlayFXEffect{ effectType = 'a', rerouteID = GAMEOBJ:GetObjectByID('1152921504606847072') }");
	});
	ASSERT_EQ(rerouted.size(), 1u);
	EXPECT_FALSE(rerouted[0].broadcast);
	EXPECT_EQ(rerouted[0].sysAddr, ClientAddress());

	const auto ignored = PacketTestUtils::Capture([&] {
		Call(*script, "self:PlayFXEffect{ effectType = 'a', ignoreID = GAMEOBJ:GetObjectByID('1152921504606847072') }");
	});
	ASSERT_EQ(ignored.size(), 1u);
	EXPECT_TRUE(ignored[0].broadcast);
	EXPECT_EQ(ignored[0].sysAddr, ClientAddress());
}

// player:Teleport{...} goes to the player's own client only
TEST_F(LuaMessageTests, TeleportGoesToThePlayersClientOnly) {
	auto* const script = Attach("L_Teleport", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847072'):Teleport{ pos = { x = 4, y = -10, z = 4.5 }, bIgnoreY = false }");
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_FALSE(sent[0].broadcast);
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::Teleport expected;
	expected.target = PLAYER;
	expected.pos = NiPoint3(4.0f, -10.0f, 4.5f);
	expected.bIgnoreY = false;
	EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));
}

// An integer field given a number that doesn't fit keeps its default
TEST_F(LuaMessageTests, BadNumbersKeepDefaults) {
	auto* const script = Attach("L_BadNumber", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] { Call(*script, "self:PlayFXEffect{ effectID = 0.5, effectType = 'x' }"); });
	const auto read = SentGameMessages<GameMessages::PlayFXEffect>(sent);
	ASSERT_EQ(read.size(), 1u);
	EXPECT_EQ(read[0].effectID, -1);
}

// The committed glue is what the generator writes from LuaMessages.json (the PacketFieldsUpToDate test runs the
// generator's check); every callback names a message
TEST(LuaMessageGlueTests, EveryCallbackAndMethodIsNamed) {
	EXPECT_NE(Lua::Messages::FindCallback(MessageType::Game::TIMER_DONE), nullptr);
	EXPECT_NE(Lua::Messages::FindCallback(MessageType::Game::COLLISION_PHANTOM), nullptr);
	for (const auto& callback : Lua::Messages::GetCallbacks()) EXPECT_EQ(std::string(callback.function).rfind("on", 0), 0u);
	for (const auto& method : Lua::Messages::GetMethods()) EXPECT_NE(method.send, nullptr);
}

// A bool field takes only a real boolean: 0, 1 or text leave its default
TEST_F(LuaMessageTests, BoolFieldsTakeOnlyBooleans) {
	auto* const script = Attach("L_Bools", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "self:PlayFXEffect{ effectType = 'a', serialize = 0 }");
		Call(*script, "self:PlayFXEffect{ effectType = 'b', serialize = 'false' }");
		Call(*script, "self:PlayFXEffect{ effectType = 'c', serialize = false }");
	});
	const auto read = SentGameMessages<GameMessages::PlayFXEffect>(sent);
	ASSERT_EQ(read.size(), 3u);
	EXPECT_TRUE(read[0].serialize);
	EXPECT_TRUE(read[1].serialize);
	EXPECT_FALSE(read[2].serialize);
}

// Teleport reads the rotation from x, y, z, w (w defaults to 1), useNavmesh, and keeps bIgnoreY true by default
TEST_F(LuaMessageTests, TeleportKeysAndDefaults) {
	auto* const script = Attach("L_TeleportKeys", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847072'):Teleport{ pos = { x = 1, y = 2, z = 3 }, y = 1, w = 0, bSetRotation = true, useNavmesh = true }");
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847072'):Teleport{}");
	});
	ASSERT_EQ(sent.size(), 2u);
	GameMessages::Teleport expected;
	expected.target = PLAYER;
	expected.pos = NiPoint3(1.0f, 2.0f, 3.0f);
	expected.rot.x = 0.0f;
	expected.rot.y = 1.0f;
	expected.rot.z = 0.0f;
	expected.rot.w = 0.0f;
	expected.bSetRotation = true;
	expected.bUseNavmesh = true;
	EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));
	const auto read = SentGameMessages<GameMessages::Teleport>(sent);
	ASSERT_EQ(read.size(), 2u);
	EXPECT_EQ(read[0].rot.y, 1.0f);
	EXPECT_EQ(read[0].rot.w, 0.0f);
	EXPECT_TRUE(read[1].bIgnoreY);
	EXPECT_FALSE(read[1].bSetRotation);
	EXPECT_EQ(read[1].rot.w, 1.0f);
	EXPECT_EQ(read[1].pos, NiPoint3());
}

// Teleport on a possessed object goes to its possessor's client; on an object no client owns, nowhere
TEST_F(LuaMessageTests, TeleportGoesToTheOwningClient) {
	auto* const script = Attach("L_TeleportOwner", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto unowned = PacketTestUtils::Capture([&] { Call(*script, "self:Teleport{ pos = { x = 1, y = 2, z = 3 } }"); });
	EXPECT_TRUE(unowned.empty());
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	other->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
	const auto possessed = PacketTestUtils::Capture([&] {
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847074'):Teleport{ pos = { x = 1, y = 2, z = 3 } }");
	});
	ASSERT_EQ(possessed.size(), 1u);
	EXPECT_FALSE(possessed[0].broadcast);
	EXPECT_EQ(possessed[0].sysAddr, ClientAddress());
}

// self:SendLuaNotificationRequest{ requestTarget = obj, messageName = "CollisionPhantom" }: obj hearing it calls
// notifyCollisionPhantom(self, obj, msg); the cancel stops it, and unknown names or missing objects are ignored
TEST_F(LuaMessageTests, NotificationRequestAndCancel) {
	auto* const script = Attach("L_Notify", R"(
function notifyCollisionPhantom(self, target, msg)
	self:SetVar("heard", (self:GetVar("heard") or 0) + 1)
	self:SetVar("from", target:GetID() .. ",")
	self:SetVar("other", msg.objectID:GetID() .. ",")
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local target = GAMEOBJ:GetObjectByID('1152921504606847074')
self:SendLuaNotificationRequest{ requestTarget = target, messageName = "CollisionPhantom" }
self:SendLuaNotificationRequest{ requestTarget = target, messageName = "CollisionPhantom" }
self:SendLuaNotificationRequest{ requestTarget = target, messageName = "NoSuchMessage" }
self:SendLuaNotificationRequest{ requestTarget = GAMEOBJ:GetObjectByID('1'), messageName = "CollisionPhantom" }
)");
	EXPECT_EQ(other->GetNotificationRequestCount(), 1u);
	GameMessages::CollisionPhantom msg;
	msg.target = OTHER;
	msg.other = player.get();
	other->HandleMsg(msg);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"heard"), 1u);
	EXPECT_EQ(object->GetVar<std::u16string>(u"from"), GeneralUtils::ASCIIToUTF16(std::to_string(OTHER) + ","));
	EXPECT_EQ(object->GetVar<std::u16string>(u"other"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + ","));

	Call(*script, "self:SendLuaNotificationCancel{ requestTarget = GAMEOBJ:GetObjectByID('1152921504606847074'), messageName = 'CollisionPhantom' }");
	EXPECT_EQ(other->GetNotificationRequestCount(), 0u);
	other->HandleMsg(msg);
	EXPECT_EQ(object->GetVar<uint64_t>(u"heard"), 1u);
}

// A script without the notify function hears nothing and stays enabled
TEST_F(LuaMessageTests, NotificationWithoutHandler) {
	auto* const script = Attach("L_NotifyNone", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:SendLuaNotificationRequest{ requestTarget = GAMEOBJ:GetObjectByID('1152921504606847074'), messageName = 'CollisionPhantom' }");
	GameMessages::CollisionPhantom msg;
	msg.target = OTHER;
	msg.other = player.get();
	other->HandleMsg(msg);
	EXPECT_FALSE(script->IsDisabled());
	EXPECT_EQ(other->GetNotificationRequestCount(), 1u);
}

// A spawner found with LEVEL:GetSpawnerByName answers the spawner messages from Lua as it does from C++
class LuaSpawnerTests : public LuaMessageTests {
protected:
	LWOOBJID spawnerID = LWOOBJID_EMPTY;
	SpawnerNode* node = nullptr;

	void SetUp() override {
		LuaMessageTests::SetUp();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(4321), 0);
		SpawnerInfo spawnerInfo{};
		spawnerInfo.spawnerID = 4400;
		spawnerInfo.name = "net";
		spawnerInfo.activeOnLoad = false;
		spawnerInfo.templateID = 4321;
		spawnerInfo.amountMaintained = 0;
		spawnerInfo.respawnTime = 5.0f;
		node = new SpawnerNode();
		node->position = NiPoint3(7.0f, 8.0f, 9.0f);
		spawnerInfo.nodes = { node };
		spawnerID = Game::zoneManager->MakeSpawner(spawnerInfo);
	}

	void TearDown() override {
		Game::zoneManager->RemoveSpawner(spawnerID);
		LuaMessageTests::TearDown();
	}

	// The same request sent from C++
	template<typename Msg>
	Msg Ask() {
		Msg msg;
		msg.Send(spawnerID);
		return msg;
	}
};

TEST_F(LuaSpawnerTests, SpawnerMessagesFromLua) {
	auto* const script = Attach("L_Spawner", "x = 1\n");
	ASSERT_NE(script, nullptr);
	ASSERT_NE(Game::entityManager->GetEntity(spawnerID), nullptr);
	Call(*script, R"(
local spawner = LEVEL:GetSpawnerByName("net")
self:SetVar("missing", LEVEL:GetSpawnerByName("none") == nil)
self:SetVar("found", spawner:GetID() .. ",")
self:SetVar("wasActive", spawner:SpawnerActivate().bSpawnerWasAlreadyActive)
self:SetVar("active", spawner:SpawnerIsActive().bActive)
spawner:SpawnerDeactivate()
spawner:SpawnerSetNumToMaintain{ uiNum = 3 }
spawner:SpawnerSetMaxToSpawn{ iNum = 7 }
spawner:SpawnerSetRespawnTime{ fTime = 2.5 }
spawner:SpawnerSetSpawnTemplateID{ iObjTemplate = 4321 }
spawner:SpawnerSpawnNewAtIndex{ spawnLocIndex = 0 }
self:SetVar("num", spawner:SpawnerGetNumToMaintain().uiNum)
self:SetVar("nodes", spawner:SpawnerGetNumNodes().uiNum)
self:SetVar("total", spawner:SpawnerGetTotalSpawned().iSpawned)
self:SetVar("spawned", #spawner:SpawnerGetAllObjectIDsSpawned().objects)
self:SetVar("x", spawner:GetPositionOfSpawner().pos.x)
self:SetVar("w", spawner:GetRotationOfSpawner().w)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"missing"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"found"), GeneralUtils::ASCIIToUTF16(std::to_string(spawnerID) + ","));
	EXPECT_FALSE(object->GetVar<bool>(u"wasActive"));
	EXPECT_TRUE(object->GetVar<bool>(u"active"));
	EXPECT_FALSE(Ask<GameMessages::SpawnerIsActive>().bActive);
	EXPECT_EQ(object->GetVar<uint64_t>(u"num"), Ask<GameMessages::SpawnerGetNumToMaintain>().uiNum);
	EXPECT_EQ(Ask<GameMessages::SpawnerGetNumToMaintain>().uiNum, 3u);
	EXPECT_EQ(Ask<GameMessages::SpawnerGetMaxToSpawn>().iNum, 7);
	EXPECT_EQ(Ask<GameMessages::SpawnerGetRespawnTime>().fTime, 2.5f);
	EXPECT_EQ(object->GetVar<uint64_t>(u"nodes"), 1u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"total"), 1u);
	EXPECT_EQ(Ask<GameMessages::SpawnerGetTotalSpawned>().iSpawned, 1);
	EXPECT_EQ(object->GetVar<uint64_t>(u"spawned"), Ask<GameMessages::SpawnerGetAllObjectIDsSpawned>().objects.size());
	EXPECT_EQ(object->GetVar<uint64_t>(u"x"), 7u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"w"), 1u);
}

// A script asking about NotifySpawnerOfDeath on a spawner hears notifyNotifySpawnerOfDeath(self, spawner, msg) when
// something it spawned dies, with msg.objectID the object that died
TEST_F(LuaSpawnerTests, NotifySpawnerOfDeathReachesLua) {
	auto* const script = Attach("L_SpawnerDeath", R"(
function notifyNotifySpawnerOfDeath(self, spawner, msg)
	self:SetVar("spawner", spawner:GetID() .. ",")
	self:SetVar("died", msg.objectID:GetID() .. ",")
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local spawner = LEVEL:GetSpawnerByName("net")
self:SendLuaNotificationRequest{ requestTarget = spawner, messageName = "NotifySpawnerOfDeath" }
spawner:SpawnerSpawnNewAtIndex{ spawnLocIndex = 0 }
)");
	const auto spawned = Ask<GameMessages::SpawnerGetAllObjectIDsSpawned>().objects;
	ASSERT_EQ(spawned.size(), 1u);
	auto* const victim = Game::entityManager->GetEntity(spawned[0]);
	ASSERT_NE(victim, nullptr);
	victim->Kill();
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"spawner"), GeneralUtils::ASCIIToUTF16(std::to_string(spawnerID) + ","));
	EXPECT_EQ(object->GetVar<std::u16string>(u"died"), GeneralUtils::ASCIIToUTF16(std::to_string(spawned[0]) + ","));
}

// The missing-API tally: names from Lua errors and from object methods the server doesn't have
TEST(LuaMissingTests, ParsesErrors) {
	Lua::Missing::Clear();
	EXPECT_TRUE(Lua::Missing::NoteError("scripts\\a.lua:9: attempt to call method 'GetZoneControlID' (a nil value)", "a.lua"));
	EXPECT_TRUE(Lua::Missing::NoteError("b.lua:39: attempt to call method 'GetZoneControlID' (a nil value)", "b.lua"));
	EXPECT_TRUE(Lua::Missing::NoteError("c.lua:93: attempt to index global 'RESMGR' (a nil value)", "c.lua"));
	EXPECT_TRUE(Lua::Missing::NoteError("d.lua:1: attempt to call global 'DoThing' (a nil value)", "d.lua"));
	EXPECT_TRUE(Lua::Missing::NoteError("e.lua:1: attempt to call field 'insertAll' (a nil value)", "e.lua"));
	EXPECT_FALSE(Lua::Missing::NoteError("f.lua:11: attempt to index a nil value", "f.lua"));
	EXPECT_FALSE(Lua::Missing::NoteError("g.lua:1: attempt to call global 'x' (a number value)", "g.lua"));
	const auto list = Lua::Missing::List();
	ASSERT_EQ(list.size(), 4u);
	EXPECT_EQ(list[0].name, "GetZoneControlID");
	EXPECT_EQ(list[0].kind, "method");
	EXPECT_EQ(list[0].count, 2u);
	EXPECT_EQ(list[0].script, "a.lua");
	EXPECT_TRUE(std::ranges::any_of(list, [](const auto& e) { return e.name == "RESMGR" && e.kind == "global"; }));
	Lua::Missing::Clear();
	EXPECT_TRUE(Lua::Missing::List().empty());
}

TEST_F(LuaMessageTests, MissingMethodsAndErrorsAreTallied) {
	Lua::Missing::Clear();
	auto* const script = Attach("L_Missing", R"(
function onStartup(self)
	self:NoSuchMethodYet{}
	self:NoSuchMethodYet{}
	GAMEOBJ:GetZoneControlIDNotThere()
end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(object.get());
	EXPECT_TRUE(script->IsDisabled());
	const auto list = Lua::Missing::List();
	ASSERT_EQ(list.size(), 2u);
	EXPECT_EQ(list[0].name, "NoSuchMethodYet");
	EXPECT_EQ(list[0].count, 2u);
	EXPECT_EQ(list[0].script, "scripts\\ai\\DLU_TEST\\L_Missing.lua");
	EXPECT_EQ(list[1].name, "GetZoneControlIDNotThere");
	EXPECT_EQ(list[1].kind, "method");
	Lua::Missing::Clear();
}

// A forced Lua script that turns itself off hands its objects to the script's C++ port
class LuaFallbackTests : public LuaMessageTests {
protected:
	// The geyser's C++ port starts the timers startSkill and killSelf in its OnStartup
	static constexpr const char* GEYSER = "scripts\\ai\\FV\\L_FV_MAELSTROM_GEYSER.lua";

	LuaScript* AttachForced(const std::string& relative, const std::string& scriptName, const std::string& code) {
		WriteFile(dir / relative, code);
		Lua::Engine::Settings settings;
		settings.scriptsDir = dir.Path();
		settings.forceAll = true;
		Lua::Engine::Configure(settings);
		auto* const script = dynamic_cast<LuaScript*>(CppScripts::GetScript(object.get(), scriptName));
		if (!script) return nullptr;
		object->AddComponent<ScriptComponent>(-1)->SetScript(script);
		return script;
	}

	// The fallback happens a frame after the error; timers started then run a frame later
	void Frames() {
		for (int i = 0; i < 3; i++) object->Update(0.0f);
	}

	CppScripts::Script* Running() { return object->GetComponent<ScriptComponent>()->GetScript(); }
};

TEST_F(LuaFallbackTests, OnStartupErrorFallsBack) {
	auto* const script = AttachForced("ai/FV/L_FV_MAELSTROM_GEYSER.lua", GEYSER, R"(
function onStartup(self)
	GAMEOBJ:GetTimer():AddTimerWithCancel(30, "luaTimer", self)
	GAMEOBJ:NotThereYet()
end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(object.get());
	EXPECT_TRUE(script->IsDisabled());
	// not inside the dispatch the error happened in
	EXPECT_EQ(Running(), script);
	Frames();
	auto* const cpp = CppScripts::GetCppScript(GEYSER);
	ASSERT_NE(cpp, nullptr);
	EXPECT_EQ(Running(), cpp);
	EXPECT_TRUE(object->HasTimer("startSkill"));
	EXPECT_TRUE(object->HasTimer("killSelf"));
	EXPECT_FALSE(object->HasTimer("luaTimer"));
	// objects made from now on get the C++ script at once
	EXPECT_EQ(CppScripts::GetScript(other.get(), GEYSER), cpp);
}

TEST_F(LuaFallbackTests, LaterCallbackErrorFallsBack) {
	auto* const script = AttachForced("ai/FV/L_FV_MAELSTROM_GEYSER.lua", GEYSER, R"(
function onStartup(self)
	GAMEOBJ:GetTimer():AddTimerWithCancel(30, "luaTimer", self)
	self:SendLuaNotificationRequest{ requestTarget = GAMEOBJ:GetObjectByID('1152921504606847074'), messageName = "CollisionPhantom" }
end
function onCollisionPhantom(self, msg)
	error("broken")
end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(object.get());
	object->Update(0.0f);
	EXPECT_TRUE(object->HasTimer("luaTimer"));
	EXPECT_EQ(other->GetNotificationRequestCount(), 1u);

	GameMessages::CollisionPhantom msg;
	msg.target = OBJECT;
	msg.other = player.get();
	object->HandleMsg(msg);
	EXPECT_TRUE(script->IsDisabled());
	Frames();
	EXPECT_EQ(Running(), CppScripts::GetCppScript(GEYSER));
	EXPECT_FALSE(object->HasTimer("luaTimer"));
	EXPECT_EQ(other->GetNotificationRequestCount(), 0u);
	EXPECT_TRUE(object->HasTimer("startSkill"));
}

TEST_F(LuaFallbackTests, NoCppScriptNoFallback) {
	auto* const script = AttachForced("ai/DLU_TEST/L_NO_PORT.lua", "scripts\\ai\\DLU_TEST\\L_NO_PORT.lua", "function onStartup(self) error('broken') end\n");
	ASSERT_NE(script, nullptr);
	EXPECT_EQ(CppScripts::GetCppScript("scripts\\ai\\DLU_TEST\\L_NO_PORT.lua"), nullptr);
	script->OnStartup(object.get());
	EXPECT_TRUE(script->IsDisabled());
	Frames();
	EXPECT_EQ(Running(), script);
}

// A Lua file that doesn't load never runs: the object gets the C++ script straight away
TEST_F(LuaFallbackTests, FailedLoadUsesCpp) {
	WriteFile(dir / "ai/FV/L_FV_MAELSTROM_GEYSER.lua", "function onStartup(self\n");
	Lua::Engine::Settings settings;
	settings.scriptsDir = dir.Path();
	settings.forceAll = true;
	Lua::Engine::Configure(settings);
	EXPECT_EQ(CppScripts::GetScript(object.get(), GEYSER), CppScripts::GetCppScript(GEYSER));
}

// GAMEOBJ:GetZoneControlID() is the zone control object (nil without one); LEVEL:GetCurrentZoneID() the map ID
TEST_F(LuaMessageTests, ZoneControlAndZoneID) {
	auto* const script = Attach("L_Zone", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:SetVar('none', GAMEOBJ:GetZoneControlID() == nil)");
	EXPECT_TRUE(object->GetVar<bool>(u"none"));
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	EntityInfo zoneInfo = info;
	zoneInfo.lot = 999;
	auto* const zone = Game::entityManager->CreateEntity(zoneInfo, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	ASSERT_EQ(Game::entityManager->GetZoneControlEntity(), zone);
	Call(*script, R"(
local zc = GAMEOBJ:GetZoneControlID()
self:SetVar("zc", zc and (zc:GetID() .. ",") or "none")
self:SetVar("zone", LEVEL:GetCurrentZoneID())
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"zc"), GeneralUtils::ASCIIToUTF16(std::to_string(zone->GetObjectID()) + ","));
	EXPECT_EQ(object->GetVar<uint64_t>(u"zone"), Game::zoneManager->GetZoneID().GetMapID());
}

// PlayAnimation, StopFXEffect and NotifyClientObject from Lua carry the bytes of their structs
TEST_F(LuaMessageTests, AnimationEffectAndNotifyBytes) {
	auto* const script = Attach("L_Anim", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "self:PlayAnimation{ animationID = 'wave', bPlayImmediate = true }");
		Call(*script, "self:StopFXEffect{ name = 'glow' }");
		Call(*script, "self:NotifyClientObject{ name = 'open', param1 = 2, paramObj = GAMEOBJ:GetObjectByID('1152921504606847074'), paramStr = 'x' }");
	});
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::PlayAnimation animation;
	animation.target = OBJECT;
	animation.animationID = u"wave";
	animation.bPlayImmediate = true;
	EXPECT_PACKET_EQ(StructPacket(animation), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::StopFXEffect stop;
	stop.target = OBJECT;
	stop.name = "glow";
	EXPECT_PACKET_EQ(StructPacket(stop), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::NotifyClientObject notify;
	notify.target = OBJECT;
	notify.name = u"open";
	notify.param1 = 2;
	notify.paramObj = OTHER;
	notify.paramStr = "x";
	EXPECT_PACKET_EQ(StructPacket(notify), PacketTestUtils::FromCapture(sent[2]));
}

// IsDead, GetFlag and GetMissionState answer from the object's handlers, under the scripts' key names
TEST_F(LuaMessageTests, RequestsReturnTheirKeys) {
	auto* const script = Attach("L_Requests", "x = 1\n");
	ASSERT_NE(script, nullptr);
	object->RegisterMsg(MessageType::Game::IS_DEAD, [](GameMessages::GameMsg& msg) {
		static_cast<GameMessages::IsDead&>(msg).bDead = true;
		return true;
	});
	object->RegisterMsg(MessageType::Game::GET_FLAG, [](GameMessages::GameMsg& msg) {
		auto& flag = static_cast<GameMessages::GetFlag&>(msg);
		flag.flag = flag.flagID == 77;
		return true;
	});
	object->RegisterMsg(MessageType::Game::GET_MISSION_STATE, [](GameMessages::GameMsg& msg) {
		auto& state = static_cast<GameMessages::GetMissionState&>(msg);
		if (state.missionID == 5) state.missionState = eMissionState::ACTIVE;
		return true;
	});
	Call(*script, R"(
self:SetVar("dead", self:IsDead().bDead)
self:SetVar("flag", self:GetFlag{ iFlagID = 77 }.bFlag)
self:SetVar("noflag", self:GetFlag{ iFlagID = 78 }.bFlag)
self:SetVar("state", self:GetMissionState{ missionID = 5 }.missionState)
self:SetVar("lot", self:GetLOT().objtemplate)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"dead"));
	EXPECT_TRUE(object->GetVar<bool>(u"flag"));
	EXPECT_FALSE(object->GetVar<bool>(u"noflag"));
	EXPECT_EQ(object->GetVar<uint64_t>(u"state"), static_cast<uint64_t>(eMissionState::ACTIVE));
	EXPECT_EQ(object->GetVar<uint64_t>(u"lot"), 4321u);
}

// NotifyClientZoneObject and SetName carry their structs' bytes; GetRotation gives x, y, z, w
TEST_F(LuaMessageTests, ZoneNotifySetNameAndRotation) {
	auto* const script = Attach("L_ZoneNotify", "x = 1\n");
	ASSERT_NE(script, nullptr);
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	object->AddComponent<SimplePhysicsComponent>(-1)->SetRotation(NiQuaternion(0.5f, 0.5f, 0.5f, 0.5f));
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "self:NotifyClientZoneObject{ name = 'go', paramStr = 'now' }");
		Call(*script, "self:SetName{ name = 'Bob' }");
	});
	ASSERT_EQ(sent.size(), 2u);
	EXPECT_EQ(object->GetVar<std::string>(u"npcName"), "Bob"); // GetName answers with it from now on
	GameMessages::NotifyClientZoneObject notify;
	notify.target = OBJECT;
	notify.name = u"go";
	notify.paramStr = "now";
	EXPECT_PACKET_EQ(StructPacket(notify), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::SetName name;
	name.target = OBJECT;
	name.name = u"Bob";
	EXPECT_PACKET_EQ(StructPacket(name), PacketTestUtils::FromCapture(sent[1]));
	Call(*script, "local r = self:GetRotation() self:SetVar('r', r.x + r.y * 10 + r.z * 100 + r.w * 1000)");
	EXPECT_DOUBLE_EQ(object->GetVar<double>(u"r"), 555.5);
}

// obj:ObjectLoaded{ objectID = self, templateID = ... } tells obj's handlers (the zone control object's script hears
// onObjectLoaded); it is a server message, nothing goes to the clients
TEST_F(LuaMessageTests, ObjectLoadedReachesTheTarget) {
	auto* const script = Attach("L_Loaded", R"(
function onObjectLoaded(self, msg)
	self:SetVar("loaded", msg.objectID:GetID() .. "," .. msg.templateID)
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ObjectLoaded heard;
	other->RegisterMsg(MessageType::Game::OBJECT_LOADED, [&heard](GameMessages::GameMsg& msg) {
		heard = static_cast<GameMessages::ObjectLoaded&>(msg);
		return true;
	});
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847074'):ObjectLoaded{ objectID = self, templateID = self:GetLOT().objtemplate }");
	});
	EXPECT_TRUE(sent.empty());
	EXPECT_EQ(heard.objectID, OBJECT);
	EXPECT_EQ(heard.lot, 4321);

	GameMessages::ObjectLoaded msg;
	msg.target = OBJECT;
	msg.objectID = OTHER;
	msg.lot = 12;
	object->HandleMsg(msg);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"loaded"), GeneralUtils::ASCIIToUTF16(std::to_string(OTHER) + ",12"));
}

// SetHealth / GetHealth / SetMaxHealth / GetMaxHealth go to the object's DestroyableComponent; GetAnimationTime to
// its RenderComponent (0 for an animation it doesn't have)
TEST_F(LuaMessageTests, HealthAndAnimationTime) {
	auto* const script = Attach("L_Health", "x = 1\n");
	ASSERT_NE(script, nullptr);
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	object->AddComponent<RenderComponent>(-1);
	Call(*script, R"(
self:SetMaxHealth{ health = 12 }
self:SetHealth{ health = 7 }
self:SetVar("health", self:GetHealth().health)
self:SetVar("max", self:GetMaxHealth{}.health)
self:SetVar("time", self:GetAnimationTime{ animationID = "none" }.time)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(destroyable->GetHealth(), 7);
	EXPECT_EQ(destroyable->GetMaxHealth(), 12.0f);
	EXPECT_EQ(object->GetVar<uint64_t>(u"health"), 7u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"max"), 12u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"time"), 0u);
}

// SetFlag and RequestDie from a server script stay on the server: the object's handlers get them as sent within the
// server, nothing goes on the wire
TEST_F(LuaMessageTests, SetFlagAndRequestDieStayOnTheServer) {
	auto* const script = Attach("L_ServerOnly", "x = 1\n");
	ASSERT_NE(script, nullptr);
	GameMessages::SetFlag flag;
	bool flagFromClient = true;
	player->RegisterMsg(MessageType::Game::SET_FLAG, [&](GameMessages::GameMsg& msg) {
		auto& event = static_cast<GameMessages::NetGameMsgEvent<GameMessages::SetFlag>&>(msg);
		flag = event.msg;
		flagFromClient = event.IsFromClient();
		return true;
	});
	GameMessages::RequestDie request;
	object->RegisterMsg(MessageType::Game::REQUEST_DIE, [&](GameMessages::GameMsg& msg) {
		request = static_cast<GameMessages::NetGameMsgEvent<GameMessages::RequestDie>&>(msg).msg;
		return true;
	});
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "GAMEOBJ:GetObjectByID('1152921504606847072'):SetFlag{ iFlagID = 1234, bFlag = true }");
		Call(*script, "self:RequestDie{ killerID = GAMEOBJ:GetObjectByID('1152921504606847072'), killType = 1, deathType = 'fall' }");
	});
	EXPECT_TRUE(sent.empty());
	EXPECT_FALSE(flagFromClient);
	EXPECT_EQ(flag.iFlagID, 1234);
	EXPECT_TRUE(flag.bFlag);
	EXPECT_EQ(request.killerID, PLAYER);
	EXPECT_EQ(request.killType, eKillType::SILENT);
	EXPECT_EQ(request.deathType, u"fall");
	EXPECT_FALSE(request.bSpawnLoot);
}

// Die from a server script kills the object on the server, which sends Die to the clients with the script's keys
TEST_F(LuaMessageTests, DieKillsOnTheServer) {
	auto* const script = Attach("L_Die", "x = 1\n");
	ASSERT_NE(script, nullptr);
	object->AddComponent<DestroyableComponent>(-1);
	bool died = false;
	object->AddDieCallback([&died]() { died = true; });
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "self:Die{ killType = 1, deathType = 'fall' }");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(died);
	const auto deaths = SentGameMessages<GameMessages::Die>(sent);
	ASSERT_EQ(deaths.size(), 1u);
	EXPECT_EQ(deaths[0].target, OBJECT);
	EXPECT_EQ(deaths[0].killType, eKillType::SILENT);
}

// SetNetworkVar: SetVar's typing, kept apart from the object's own vars, sent to the clients as one
// ScriptNetworkVarUpdate per call; nil removes it on the server and sends nothing
TEST_F(LuaMessageTests, NetworkVars) {
	auto* const script = Attach("L_NetVars", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, "self:SetNetworkVar('count', 5)");
		Call(*script, "self:SetNetworkVar('list', { 1.5, true })");
		Call(*script, "self:SetNetworkVar('name', '|5')");
		Call(*script, "self:SetNetworkVar('count', nil)");
	});
	const auto updates = SentGameMessages<GameMessages::ScriptNetworkVarUpdate>(sent);
	ASSERT_EQ(updates.size(), 3u);
	const auto text = [](const LDFBaseData& data) { return GeneralUtils::ASCIIToUTF16(data.GetString()); };
	EXPECT_EQ(updates[0].tableOfVars, text(LDFData<uint64_t>(u"count", 5)));
	EXPECT_EQ(updates[1].tableOfVars, text(LDFData<double>(u"list.1", 1.5)) + u"\n" + text(LDFData<bool>(u"list.2", true)));
	EXPECT_EQ(updates[2].tableOfVars, text(LDFData<std::u16string>(u"name", u"5")));
	GameMessages::ScriptNetworkVarUpdate expected;
	expected.target = OBJECT;
	expected.tableOfVars = updates[0].tableOfVars;
	EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));

	const auto& network = object->GetNetworkSettings().values;
	EXPECT_FALSE(network.contains(u"count"));
	EXPECT_TRUE(network.contains(u"list.1"));
	EXPECT_FALSE(object->HasVar(u"name"));
	Call(*script, R"(
self:SetVar("got", self:GetNetworkVar("name") .. "," .. self:GetNetworkVar("list")[1])
self:SetVar("local", self:GetVar("name") == nil)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"got"), u"5,1.5");
	EXPECT_TRUE(object->GetVar<bool>(u"local"));
}

// BelongsToFaction{ factionID }.bIsInFaction asks the DestroyableComponent; GAMEOBJ:DeleteObject(obj) removes obj
TEST_F(LuaMessageTests, FactionAndDeleteObject) {
	auto* const script = Attach("L_Faction", "x = 1\n");
	ASSERT_NE(script, nullptr);
	object->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(6);
	Call(*script, R"(
self:SetVar("in", self:BelongsToFaction{ factionID = 6 }.bIsInFaction)
self:SetVar("out", self:BelongsToFaction{ factionID = 7 }.bIsInFaction)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"in"));
	EXPECT_FALSE(object->GetVar<bool>(u"out"));

	Call(*script, "GAMEOBJ:DeleteObject(GAMEOBJ:GetObjectByID('1152921504606847074'))");
	Game::entityManager->UpdateEntities(0.0f);
	EXPECT_EQ(Game::entityManager->GetEntity(OTHER), nullptr);
	other.release();
}

// SetProximityRadius{ radius, name } makes a named proximity (a radius of 0 is ignored); GetProximityObjects{ name }
// lists what is inside; onProximityUpdate hears name, status, objId and the monitor's own objType
TEST_F(LuaMessageTests, Proximity) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("INSERT INTO Objects VALUES (4321, 'thing', 'Enemies', 0);");
	object->RegisterMsg(&Entity::MsgSetProximityRadius); // Initialize registers it in a zone
	auto* const script = Attach("L_Prox", R"(
function onProximityUpdate(self, msg)
	self:SetVar("heard", msg.name .. "," .. msg.status .. "," .. msg.objId:GetID() .. "," .. msg.objType)
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:SetProximityRadius{ radius = 0, name = 'none' }");
	EXPECT_EQ(object->GetComponent<ProximityMonitorComponent>(), nullptr);
	Call(*script, R"(
self:SetProximityRadius{ radius = 5, name = 'near' }
self:SetVar("count", #self:GetProximityObjects{ name = 'near' }.objects)
self:SetVar("unknown", #self:GetProximityObjects{ name = 'other' }.objects)
)");
	ASSERT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	auto* const monitor = object->GetComponent<ProximityMonitorComponent>();
	ASSERT_NE(monitor, nullptr);
	EXPECT_TRUE(monitor->GetProximitiesData().contains("near"));
	EXPECT_EQ(object->GetVar<uint64_t>(u"count"), 0u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"unknown"), 0u);

	object->OnCollisionProximity(OTHER, "near", "LEAVE");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("near,LEAVE," + std::to_string(OTHER) + ",Enemies"));
}

// GetName: the object's given name (npcName) if it has one, else its LOT's Objects name
TEST_F(LuaMessageTests, GetName) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("INSERT INTO Objects VALUES (4321, 'thing', 'Enemies', 0);");
	object->RegisterMsg(&Entity::MsgGetName);
	other->RegisterMsg(&Entity::MsgGetName);
	other->SetVar<std::string>(u"npcName", "Bob");
	auto* const script = Attach("L_Name", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("mine", self:GetName().name)
self:SetVar("theirs", GAMEOBJ:GetObjectByID('1152921504606847074'):GetName().name)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"mine"), u"thing");
	EXPECT_EQ(object->GetVar<std::u16string>(u"theirs"), u"Bob");
}

// FaceTarget turns the object toward target, or toward location, plus degreesOff about its up axis
TEST_F(LuaMessageTests, FaceTarget) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	object->AddComponent<SimplePhysicsComponent>(-1);
	other->AddComponent<SimplePhysicsComponent>(-1)->SetPosition(NiPoint3(10.0f, 0.0f, 0.0f));
	object->RegisterMsg(&Entity::MsgFaceTarget);
	auto* const script = Attach("L_Face", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto expectRotation = [&](const NiQuaternion& expected) {
		const auto& rotation = object->GetRotation();
		EXPECT_NEAR(std::abs(glm::dot(rotation, expected)), 1.0f, 1e-4f);
	};
	Call(*script, "self:FaceTarget{ target = GAMEOBJ:GetObjectByID('1152921504606847074') }");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	expectRotation(QuatUtils::LookAt(NiPoint3Constant::ZERO, NiPoint3(10.0f, 0.0f, 0.0f)));
	Call(*script, "self:FaceTarget{ location = { x = -5, y = 0, z = 0 }, degreesOff = 90 }");
	expectRotation(QuatUtils::AxisAngle(NiPoint3Constant::UNIT_Y, 90.0f * QuatUtils::PI_OVER_180) * QuatUtils::LookAt(NiPoint3Constant::ZERO, NiPoint3(-5.0f, 0.0f, 0.0f)));
}

// StopPathing reaches the object's handlers; GetSkills gives the skill IDs as a list
TEST_F(LuaMessageTests, StopPathingAndGetSkills) {
	int32_t stops = 0;
	object->RegisterMsg(MessageType::Game::STOP_PATHING, [&stops](GameMessages::GameMsg&) { stops++; return true; });
	object->RegisterMsg(MessageType::Game::GET_SKILLS, [](GameMessages::GameMsg& msg) {
		static_cast<GameMessages::GetSkills&>(msg).skills = { 1u, 3u, 7u };
		return true;
	});
	auto* const script = Attach("L_Skills", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:StopPathing()
local skills = self:GetSkills().skills
self:SetVar("skills", #skills .. ":" .. skills[1] .. "," .. skills[2] .. "," .. skills[3])
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(stops, 1);
	EXPECT_EQ(object->GetVar<std::u16string>(u"skills"), u"3:1,3,7");
}

// UpdateMissionTask goes to the target object's handlers with every key; a script there hears it
TEST_F(LuaMessageTests, UpdateMissionTask) {
	GameMessages::UpdateMissionTask heard;
	other->RegisterMsg(MessageType::Game::UPDATE_MISSION_TASK, [&heard](GameMessages::GameMsg& msg) {
		heard = static_cast<GameMessages::UpdateMissionTask&>(msg);
		return true;
	});
	auto* const script = Attach("L_Task", R"(
function onUpdateMissionTask(self, msg)
	self:SetVar("heard", msg.taskType .. "," .. msg.value .. "," .. msg.value2 .. "," .. msg.target:GetID())
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
GAMEOBJ:GetObjectByID('1152921504606847074'):UpdateMissionTask{ target = self, value = 2.5, value2 = 4096,
	taskType = "performact_time", wsValue = "poi", fromTeam = true, bUpdateTeam = true }
self:UpdateMissionTask{ target = self, value = 1, value2 = 2, taskType = "kill" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(heard.target, OTHER);
	EXPECT_EQ(heard.taskTarget, OBJECT);
	EXPECT_FLOAT_EQ(heard.value, 2.5f);
	EXPECT_EQ(heard.value2, 4096); // Lua numbers are floats here: exact to 2^24
	EXPECT_EQ(heard.taskType, u"performact_time");
	EXPECT_EQ(heard.wsValue, u"poi");
	EXPECT_TRUE(heard.fromTeam);
	EXPECT_TRUE(heard.bUpdateTeam);
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("kill,1,2," + std::to_string(OBJECT)));
}

// The activity calls: users (ascending by ID), their 10 values, and the activity's named timers, whose updates
// and done reach the object's script a frame later
TEST_F(LuaMessageTests, ActivityUsersAndTimers) {
	auto* const activity = object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_Activity", R"(
function onActivityTimerUpdate(self, msg)
	self:SetVar("update", msg.name .. "," .. msg.timeElapsed .. "," .. msg.timeRemaining)
end
function onActivityTimerDone(self, msg)
	self:SetVar("done", msg.name)
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:AddActivityUser{ userID = other }
self:AddActivityUser{ userID = player }
local users = self:GetAllActivityUsers().objects
self:SetVar("users", #users .. ":" .. users[1]:GetID() .. "," .. users[2]:GetID())
self:SetVar("first", self:GetActivityUser().userID:GetID())
self:SetActivityUserData{ userID = other, typeIndex = 3, value = 2.5 }
self:SetActivityUserData{ userID = other, typeIndex = 10, value = 9 }
self:SetVar("value", self:GetActivityUserData{ userID = other, typeIndex = 3 }.outValue)
self:SetVar("outside", self:GetActivityUserData{ userID = other, typeIndex = 10 }.outValue)
self:RemoveActivityUser{ userID = player }
self:SetVar("playerIn", self:ActivityUserExists{ userID = player }.bExists)
self:SetVar("otherIn", self:ActivityUserExists{ userID = other }.bExists)
self:ActivityTimerSet{ name = "t", duration = 1, updateInterval = 0.5 }
self:ActivityTimerSet{ name = "t", duration = 9 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"users"), GeneralUtils::ASCIIToUTF16("2:" + std::to_string(PLAYER) + "," + std::to_string(OTHER)));
	EXPECT_EQ(object->GetVar<std::string>(u"first"), std::to_string(PLAYER)); // an ID as text stays text
	EXPECT_DOUBLE_EQ(object->GetVar<double>(u"value"), 2.5);
	EXPECT_EQ(object->GetVar<uint64_t>(u"outside"), 0u);
	EXPECT_FALSE(object->GetVar<bool>(u"playerIn"));
	EXPECT_TRUE(object->GetVar<bool>(u"otherIn"));

	activity->Run(0.5f);
	EXPECT_FALSE(object->HasVar(u"update")); // posted: it arrives a frame later
	object->Update(0.0f);
	EXPECT_EQ(object->GetVar<std::u16string>(u"update"), u"t,0.5,0.5");
	Call(*script, R"(
local timer = self:ActivityTimerGet{ name = "t" }
self:SetVar("get", timer.timeElapsed .. "," .. timer.timeRemaining)
)");
	EXPECT_EQ(object->GetVar<std::u16string>(u"get"), u"0.5,0.5");
	activity->Run(0.75f);
	object->Update(0.0f);
	EXPECT_EQ(object->GetVar<std::u16string>(u"done"), u"t");
	Call(*script, R"(
local timer = self:ActivityTimerGet{ name = "t" }
self:SetVar("gone", timer.timeElapsed .. "," .. timer.timeRemaining)
)");
	EXPECT_EQ(object->GetVar<std::u16string>(u"gone"), u"0,-1");
}

// RESMGR:LoadObject makes the object at once and returns its ID; configData is typed as SetVar types it; the owner
// hears ChildLoaded once the object has loaded
TEST_F(LuaMessageTests, LoadObject) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const script = Attach("L_Load", R"(
function onChildLoaded(self, msg)
	self:SetVar("child", msg.childID:GetID() .. "," .. msg.templateID)
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("made", RESMGR:LoadObject{ objectTemplate = 4321, x = 1, y = 2, z = 3, owner = self,
	configData = { { "custom", 5 }, { "label", "|7" } } })
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto made = object->GetVar<std::string>(u"made"); // an ID as text stays text
	ASSERT_FALSE(made.empty());
	const LWOOBJID childID = std::stoll(made);
	auto* const child = Game::entityManager->GetEntity(childID);
	ASSERT_NE(child, nullptr);
	EXPECT_EQ(child->GetLOT(), 4321);
	EXPECT_EQ(child->GetDefaultPosition(), NiPoint3(1.0f, 2.0f, 3.0f)); // no physics here to hold it
	EXPECT_EQ(child->GetVar<uint64_t>(u"custom"), 5u);
	EXPECT_EQ(child->GetVar<std::u16string>(u"label"), u"7");
	EXPECT_FALSE(object->HasVar(u"child"));
	child->Update(0.0f); // its startup is set to run on its next update
	child->Update(0.0f);
	EXPECT_EQ(object->GetVar<std::u16string>(u"child"), GeneralUtils::ASCIIToUTF16(made + ",4321"));
	Game::entityManager->DestroyEntity(child);
	Game::entityManager->UpdateEntities(0.0f);
}

// FollowWaypoints, SetTetherPoint and GetSkillInfo carry their keys to the object's handlers
TEST_F(LuaMessageTests, WaypointsTetherAndSkillInfo) {
	GameMessages::FollowWaypoints follow;
	GameMessages::SetTetherPoint tether;
	object->RegisterMsg(MessageType::Game::FOLLOW_WAYPOINTS, [&follow](GameMessages::GameMsg& msg) {
		follow = static_cast<GameMessages::FollowWaypoints&>(msg);
		return true;
	});
	object->RegisterMsg(MessageType::Game::SET_TETHER_POINT, [&tether](GameMessages::GameMsg& msg) {
		tether = static_cast<GameMessages::SetTetherPoint&>(msg);
		return true;
	});
	object->RegisterMsg(MessageType::Game::GET_SKILL_INFO, [](GameMessages::GameMsg& msg) {
		auto& info = static_cast<GameMessages::GetSkillInfo&>(msg);
		if (info.skillID == 305) info.cooldown = 1.5f;
		return true;
	});
	auto* const script = Attach("L_Path", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:FollowWaypoints{ bUseNewPath = true, newPathName = "loop", newStartingPoint = 2 }
self:SetTetherPoint{ tetherPt = { x = 4, y = 5, z = 6 }, radius = 12 }
self:SetVar("cooldown", self:GetSkillInfo{ skillID = 305 }.cooldown)
self:CastSkill{ skillID = 305 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(follow.bUseNewPath);
	EXPECT_FALSE(follow.bPaused);
	EXPECT_TRUE(follow.bGoForward);
	EXPECT_EQ(follow.newPathName, "loop");
	EXPECT_EQ(follow.newStartingPoint, 2);
	EXPECT_EQ(tether.tetherPt, NiPoint3(4.0f, 5.0f, 6.0f));
	EXPECT_FLOAT_EQ(tether.radius, 12.0f);
	EXPECT_DOUBLE_EQ(object->GetVar<double>(u"cooldown"), 1.5);
}

// LeftTetherRadius reaches the object's script
TEST_F(LuaMessageTests, LeftTetherRadiusReachesTheScript) {
	auto* const script = Attach("L_Tethered", R"(
function onLeftTetherRadius(self, msg)
	self:SetVar("left", "yes")
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::LeftTetherRadius left;
	left.target = OBJECT;
	object->HandleMsg(left);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"left"), u"yes");
}

// SetProjectileParams sets the flight on the object's projectile physics
TEST_F(LuaMessageTests, SetProjectileParamsReachesTheProjectilePhysics) {
	auto* const projectile = object->AddComponent<ProjectilePhysicsComponent>(1);
	auto* const script = Attach("L_Ball", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local owner = GAMEOBJ:GetObjectByID("1152921504606847072")
self:SetProjectileParams{ initVel = { x = 1, y = 2, z = 3 }, iProjectileType = 1, fLifeTime = 10.0, owner = owner }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(projectile->GetOwner(), PLAYER);
	EXPECT_EQ(projectile->GetProjectileType(), 1);
	EXPECT_EQ(projectile->GetVelocity(), NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_FLOAT_EQ(projectile->GetLifeTime(), 10.0f);
}

// GetSkillInfo reads the skill's SkillBehavior row (an unknown skill leaves 0); CastSkill casts it through the
// object's skill component
TEST_F(LuaMessageTests, SkillInfoAndCastSkill) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* sql : {
		"CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);",
		"CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);",
		"CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);",
		"CREATE TABLE SkillBehavior (skillID INTEGER, locStatus INTEGER, behaviorID INTEGER, imaginationcost INTEGER, cooldowngroup INTEGER, cooldown REAL, inNpcEditor INTEGER, skillIcon INTEGER, oomSkillID TEXT, oomBehaviorEffectID INTEGER, castTypeDesc INTEGER, imBonusUI INTEGER, lifeBonusUI INTEGER, armorBonusUI INTEGER, damageUI INTEGER, hideIcon INTEGER, localize INTEGER, gate_version TEXT, cancelType INTEGER);",
		"CREATE TABLE BehaviorTemplate (behaviorID INTEGER, templateID INTEGER, effectID INTEGER, effectHandle TEXT);",
		"CREATE TABLE BehaviorParameter (behaviorID INTEGER, parameterID TEXT, value REAL);",
		"INSERT INTO SkillBehavior (skillID, behaviorID, imaginationcost, cooldowngroup, cooldown, cancelType) VALUES (90701, 900201, 3, 7, 1.5, 0);",
		"INSERT INTO BehaviorTemplate VALUES (900201, 22, 0, '');",
		"INSERT INTO BehaviorParameter VALUES (900201, 'armor', 1);",
		}) {
		CDClientDatabase::ExecuteDML(sql);
	}
	CDClientManager::GetTable<CDObjectSkillsTable>()->LoadValuesFromDatabase();
	CDClientManager::GetTable<CDSkillBehaviorTable>()->LoadValuesFromDatabase();
	CDClientManager::GetTable<CDBehaviorTemplateTable>()->LoadValuesFromDatabase();
	CDClientManager::GetTable<CDBehaviorParameterTable>()->LoadValuesFromDatabase();
	object->AddComponent<SkillComponent>(-1);
	std::vector<uint32_t> cast;
	object->RegisterMsg(MessageType::Game::CAST_SKILL, [&cast](GameMessages::GameMsg& msg) {
		cast.push_back(static_cast<GameMessages::CastSkill&>(msg).skillID);
		return true;
	});
	auto* const script = Attach("L_Skill", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local info = self:GetSkillInfo{ skillID = 90701 }
self:SetVar("info", info.behaviorID .. "," .. info.imaginationCost .. "," .. info.cooldownGroup .. "," .. info.cooldown .. "," .. info.name)
self:SetVar("unknown", self:GetSkillInfo{ skillID = 90799 }.behaviorID)
self:CastSkill{ skillID = 90701, optionalTargetID = self }
self:CastSkill{ skillID = 90799 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"info"), u"900201,3,7,1.5,");
	EXPECT_EQ(object->GetVar<uint64_t>(u"unknown"), 0u);
	EXPECT_EQ(cast, std::vector<uint32_t>{ 90701 }); // the unknown skill has no behavior: no cast
}

// Enums are given by name (case and '_' ignored): SetStunned{ StateChangeType = "PUSH" }, TerminateInteraction{
// type = 'fromInteraction' }; TerminateInteraction, DisplayMessageBox and Play2DAmbientSound go to the player's own
// client, DisplayChatBubble, SetStunned and PlayNDAudioEmitter to everyone
TEST_F(LuaMessageTests, StunsBubblesBoxesAndSounds) {
	auto* const script = Attach("L_Stun", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetStunned{ StateChangeType = "PUSH", bCantMove = true, bCantTurn = true }
self:DisplayChatBubble{ wsText = "hi" }
player:TerminateInteraction{ type = 'fromInteraction', ObjIDTerminator = self }
player:DisplayMessageBox{ bShow = true, imageID = 2, callbackClient = self, text = "go?", identifier = "box" }
self:PlayNDAudioEmitter{ m_NDAudioEventGUID = "{abc}" }
player:Play2DAmbientSound{ m_NDAudioEventGUID = "{def}" }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 6u);

	GameMessages::SetStunned stun;
	stun.target = OBJECT;
	stun.StateChangeType = eStateChangeType::PUSH;
	stun.bCantMove = true;
	stun.bCantTurn = true;
	EXPECT_PACKET_EQ(StructPacket(stun), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::DisplayChatBubble bubble;
	bubble.target = OBJECT;
	bubble.wsText = u"hi";
	EXPECT_PACKET_EQ(StructPacket(bubble), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::TerminateInteraction terminate(PLAYER, eTerminateType::FROM_INTERACTION, OBJECT);
	EXPECT_PACKET_EQ(StructPacket(terminate), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, ClientAddress());
	GameMessages::DisplayMessageBox box;
	box.target = PLAYER;
	box.bShow = true;
	box.imageID = 2;
	box.callbackClient = OBJECT;
	box.text = u"go?";
	box.identifier = u"box";
	EXPECT_PACKET_EQ(StructPacket(box), PacketTestUtils::FromCapture(sent[3]));
	EXPECT_EQ(sent[3].sysAddr, ClientAddress());
	GameMessages::PlayNDAudioEmitter emitter;
	emitter.target = OBJECT;
	emitter.NDAudioEventGUID = "{abc}";
	EXPECT_PACKET_EQ(StructPacket(emitter), PacketTestUtils::FromCapture(sent[4]));
	GameMessages::Play2DAmbientSound ambient;
	ambient.target = PLAYER;
	ambient.audioGUID = "{def}";
	EXPECT_PACKET_EQ(StructPacket(ambient), PacketTestUtils::FromCapture(sent[5]));
	EXPECT_EQ(sent[5].sysAddr, ClientAddress());
}

// An enum name that names no value is a Lua error, as the original glue raised it
TEST_F(LuaMessageTests, UnknownEnumNameIsALuaError) {
	auto* const script = Attach("L_BadEnum", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		auto* const vm = script->GetVM();
		std::string error;
		ASSERT_TRUE(vm->Load("local self = ...\nself:SetStunned{ StateChangeType = 'SIDEWAYS' }", "call", error));
		Lua::Object::Push(vm->State(), object.get());
		EXPECT_FALSE(vm->Call(1, 0, error));
		EXPECT_NE(error.find("StateChangeType: unknown value 'SIDEWAYS'"), std::string::npos) << error;
	});
	EXPECT_TRUE(sent.empty());
}

// Server-only requests: SetRotation turns the object, IsCharacter tells players, SetImmunity and IsEnemy go to the
// destroyable, FireEvent reaches the object's script as onFireEvent
TEST_F(LuaMessageTests, RotationCharacterImmunityEnemyAndEvents) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	object->AddComponent<SimplePhysicsComponent>(-1);
	object->RegisterMsg(&Entity::MsgSetRotation);
	object->RegisterMsg(&Entity::MsgIsCharacter);
	player->RegisterMsg(&Entity::MsgIsCharacter);
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->AddEnemyFaction(7);
	other->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(7);
	auto* const script = Attach("L_Misc", R"(
function onFireEvent(self, msg)
	self:SetVar("event", msg.args .. "," .. msg.senderID:GetID())
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
self:SetRotation{ x = 0.5, y = 0.5, z = 0.5, w = 0.5 }
self:SetVar("meChar", self:IsCharacter().isChar)
self:SetVar("playerChar", player:IsCharacter().isChar)
self:SetImmunity{ immunity = true }
self:SetVar("enemy", self:IsEnemy{ targetID = other }.enemy)
self:SetVar("notEnemy", self:IsEnemy{ targetID = player }.enemy)
self:FireEvent{ senderID = other, args = "go" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetRotation(), NiQuaternion(0.5f, 0.5f, 0.5f, 0.5f));
	EXPECT_FALSE(object->GetVar<bool>(u"meChar"));
	EXPECT_TRUE(object->GetVar<bool>(u"playerChar"));
	EXPECT_TRUE(destroyable->IsImmune());
	EXPECT_TRUE(object->GetVar<bool>(u"enemy"));
	EXPECT_FALSE(object->GetVar<bool>(u"notEnemy")); // no destroyable
	EXPECT_EQ(object->GetVar<std::u16string>(u"event"), GeneralUtils::ASCIIToUTF16("go," + std::to_string(OTHER)));
}

// AddMission, TransferToLastNonInstance, GetInventoryItemInSlot, SetPathingSpeed and ContinueWaypoints carry their
// keys to the handlers; EquipInventory, UnEquipInventory and RemoveItemFromInventory reach the inventory as sent
// within the server (nothing on the wire)
TEST_F(LuaMessageTests, MissionsTransfersAndInventoryRequests) {
	std::vector<std::string> heard;
	const auto hear = [&heard](Entity& entity, const MessageType::Game id, std::function<std::string(GameMessages::GameMsg&)> describe) {
		entity.RegisterMsg(id, [&heard, describe](GameMessages::GameMsg& msg) { heard.push_back(describe(msg)); return true; });
	};
	hear(*player, MessageType::Game::ADD_MISSION, [](auto& msg) { return "add " + std::to_string(static_cast<GameMessages::AddMission&>(msg).missionID); });
	hear(*player, MessageType::Game::TRANSFER_TO_LAST_NON_INSTANCE, [](auto& msg) {
		return std::string("transfer ") + (static_cast<GameMessages::TransferToLastNonInstance&>(msg).bUseLastPosition ? "last" : "given");
	});
	hear(*player, MessageType::Game::GET_INVENTORY_ITEM_IN_SLOT, [](auto& msg) {
		auto& slot = static_cast<GameMessages::GetInventoryItemInSlot&>(msg);
		slot.itemID = OTHER;
		return "slot " + std::to_string(slot.slot) + "," + std::to_string(slot.inventoryType);
	});
	hear(*object, MessageType::Game::SET_PATHING_SPEED, [](auto& msg) { return "speed " + std::to_string(static_cast<int32_t>(static_cast<GameMessages::SetPathingSpeed&>(msg).speed)); });
	hear(*object, MessageType::Game::CONTINUE_WAYPOINTS, [](auto&) { return std::string("continue"); });
	hear(*player, MessageType::Game::EQUIP_INVENTORY, [](auto& msg) {
		return "equip " + std::to_string(static_cast<GameMessages::EquipInventoryEvent&>(msg).msg.itemToEquip);
	});
	hear(*player, MessageType::Game::UN_EQUIP_INVENTORY, [](auto& msg) {
		return "unequip " + std::to_string(static_cast<GameMessages::UnEquipInventoryEvent&>(msg).msg.itemToUnequip);
	});
	hear(*player, MessageType::Game::REMOVE_ITEM_FROM_INVENTORY, [](auto& msg) {
		const auto& remove = static_cast<GameMessages::RemoveItemFromInventoryEvent&>(msg).msg;
		return "remove " + std::to_string(remove.iObjTemplate) + "," + std::to_string(remove.iStackCount) + "," + std::to_string(remove.eInvType);
	});
	auto* const script = Attach("L_Requests", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
player:AddMission{ missionID = 1727 }
player:TransferToLastNonInstance{ playerID = player }
self:SetVar("item", player:GetInventoryItemInSlot{ slot = 3, inventoryType = 5 }.itemID:GetID())
self:SetPathingSpeed{ speed = 10 }
self:ContinueWaypoints()
player:EquipInventory{ itemtoequip = other }
player:UnEquipInventory{ itemtounequip = other }
player:RemoveItemFromInventory{ iObjTemplate = 6086, iStackCount = 2, eInvType = 2 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(sent.empty());
	const std::vector<std::string> expected{
		"add 1727", "transfer last", "slot 3,5", "speed 10", "continue",
		"equip " + std::to_string(OTHER), "unequip " + std::to_string(OTHER), "remove 6086,2,2",
	};
	EXPECT_EQ(heard, expected);
	EXPECT_EQ(object->GetVar<std::string>(u"item"), std::to_string(OTHER));
}

// NotifyObject reaches the target's handlers within the server and its script as onNotifyObject; GetType,
// GetInvItemCount, GetHasMission and ChargeActivityCost answer; onArrived hears the mover; CancelMission tells the
// player's own client
TEST_F(LuaMessageTests, NotifyObjectTypesArrivalsAndCancelMission) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("INSERT INTO Objects VALUES (4321, 'thing', 'Enemies', 0);");
	object->RegisterMsg(&Entity::MsgGetType);
	auto* const script = Attach("L_Notify", R"(
function onNotifyObject(self, msg)
	self:SetVar("notified", msg.name .. "," .. msg.param1 .. "," .. msg.ObjIDSender:GetID())
end
function onArrived(self, msg)
	self:SetVar("arrived", msg.pathType)
end
)");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
self:NotifyObject{ name = "hello", ObjIDSender = GAMEOBJ:GetObjectByID('1152921504606847074'), param1 = 4 }
self:SetVar("type", self:GetType().objType)
GAMEOBJ:GetObjectByID('1152921504606847072'):CancelMission{ missionID = 1727 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"notified"), GeneralUtils::ASCIIToUTF16("hello,4," + std::to_string(OTHER)));
	EXPECT_EQ(object->GetVar<std::u16string>(u"type"), u"Enemies");
	EXPECT_TRUE(sent.empty()); // the player has no missions here: nothing to cancel

	GameMessages::Arrived arrived;
	arrived.target = OBJECT;
	arrived.pathType = "GoTo";
	object->HandleMsg(arrived);
	EXPECT_EQ(object->GetVar<std::u16string>(u"arrived"), u"GoTo");
}

// CancelMission's bytes: int32 missionID, then the resetCompleted bit
TEST_F(LuaMessageTests, CancelMissionBytes) {
	GameMessages::CancelMission cancel;
	cancel.target = PLAYER;
	cancel.missionID = 1727;
	cancel.resetCompleted = true;
	RakNet::BitStream bytes;
	cancel.Serialize(bytes);
	EXPECT_EQ(bytes.GetNumberOfBitsUsed(), 33u);
	GameMessages::CancelMission read;
	EXPECT_TRUE(read.Deserialize(bytes));
	EXPECT_EQ(read.missionID, 1727);
	EXPECT_TRUE(read.resetCompleted);
}

// FireEventClientSide goes to everyone, Stop2DAmbientSound to the player's own client; GetInvItemCount,
// GetHasMission, ChargeActivityCost, SetImagination, StopMoving and ResetMissions carry their keys
TEST_F(LuaMessageTests, ClientEventsAndInventoryMissionQueries) {
	std::vector<std::string> heard;
	player->RegisterMsg(MessageType::Game::GET_INV_ITEM_COUNT, [&heard](GameMessages::GameMsg& msg) {
		auto& count = static_cast<GameMessages::GetInvItemCount&>(msg);
		heard.push_back("count " + std::to_string(count.iObjTemplate));
		count.itemCount = 3;
		return true;
	});
	player->RegisterMsg(MessageType::Game::GET_HAS_MISSION, [&heard](GameMessages::GameMsg& msg) {
		auto& has = static_cast<GameMessages::GetHasMission&>(msg);
		heard.push_back("has " + std::to_string(has.iMissionID));
		has.bHasMission = true;
		return true;
	});
	object->RegisterMsg(MessageType::Game::CHARGE_ACTIVITY_COST, [&heard](GameMessages::GameMsg& msg) {
		auto& charge = static_cast<GameMessages::ChargeActivityCost&>(msg);
		heard.push_back("charge " + std::to_string(charge.user));
		charge.bSucceeded = true;
		return true;
	});
	object->RegisterMsg(MessageType::Game::SET_IMAGINATION, [&heard](GameMessages::GameMsg& msg) {
		heard.push_back("imagination " + std::to_string(static_cast<GameMessages::SetImagination&>(msg).imagination));
		return true;
	});
	object->RegisterMsg(MessageType::Game::STOP_MOVING, [&heard](GameMessages::GameMsg&) { heard.push_back("stop"); return true; });
	auto* const script = Attach("L_Queries", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetVar("count", player:GetInvItemCount{ iObjTemplate = 6086 }.itemCount)
self:SetVar("has", player:GetHasMission{ iMissionID = 1727 }.bHasMission)
self:SetVar("paid", self:ChargeActivityCost{ user = player }.bSucceeded)
self:SetImagination{ imagination = 6 }
self:StopMoving()
player:ResetMissions{ missionID = 1727 }
self:FireEventClientSide{ args = "boom", senderID = self }
player:Stop2DAmbientSound{ m_NDAudioEventGUID = "{def}" }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const std::vector<std::string> expected{ "count 6086", "has 1727", "charge " + std::to_string(PLAYER), "imagination 6", "stop" };
	EXPECT_EQ(heard, expected);
	EXPECT_EQ(object->GetVar<uint64_t>(u"count"), 3u);
	EXPECT_TRUE(object->GetVar<bool>(u"has"));
	EXPECT_TRUE(object->GetVar<bool>(u"paid"));
	ASSERT_EQ(sent.size(), 2u); // ResetMissions: the player has no missions here, so nothing goes out
	GameMessages::FireEventClientSide fire;
	fire.target = OBJECT;
	fire.args = u"boom";
	fire.senderID = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(fire), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::Stop2DAmbientSound stop;
	stop.target = PLAYER;
	stop.audioGUID = "{def}";
	EXPECT_PACKET_EQ(StructPacket(stop), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
}

// A waypoint's Arrived carries the path keys and the actions, each value converted: numeric text a number,
// "true" / "false" booleans, other text a string, an empty value no value key; a GoTo's Arrived has pathType only
TEST_F(LuaMessageTests, ArrivedAtAWaypointCarriesThePathAndActions) {
	auto* const script = Attach("L_Arrive", R"(
function onArrived(self, msg)
	local text = msg.pathType .. "|" .. tostring(msg.pathName) .. "|" .. tostring(msg.wayPoint) .. "|" .. tostring(msg.isLastPoint)
	if msg.actions then
		for i = 1, #msg.actions do
			local a = msg.actions[i]
			text = text .. "|" .. a.name .. "=" .. type(a.value) .. ":" .. tostring(a.value)
		end
	end
	self:SetVar("arrived", text)
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::Arrived arrived;
	arrived.target = OBJECT;
	arrived.pathType = "Waypoint";
	arrived.hasPath = true;
	arrived.pathName = "NpcPath";
	arrived.wayPoint = 2;
	arrived.isLastPoint = true;
	arrived.actions = { { "delay", "2.5" }, { "on", "true" }, { "off", "false" }, { "emote", "wave" }, { "stop", "" }, { "odd", "nan" } };
	object->HandleMsg(arrived);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"arrived"),
		u"Waypoint|NpcPath|2|true|delay=number:2.5|on=boolean:true|off=boolean:false|emote=string:wave|stop=nil:nil|odd=string:nan");

	GameMessages::Arrived goTo;
	goTo.target = OBJECT;
	goTo.pathType = "GoTo";
	goTo.pathName = "ignored";
	object->HandleMsg(goTo);
	EXPECT_EQ(object->GetVar<std::u16string>(u"arrived"), u"GoTo|nil|nil|nil");
}

// A script with the Lua AI's waypoint events runs the waypoint actions itself, unless it suspends its movement AI
TEST_F(LuaMessageTests, LuaWaypointEventsRunTheWaypointActions) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS WorldConfig (pegravityvalue REAL);");
	auto* const movement = object->AddComponent<MovementAIComponent>(-1, MovementAIInfo{});
	auto* const script = Attach("L_WaypointEvents", R"(
function onArrived(self, msg) end
function WayPointEventFunc(self, name, value) end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(object.get());
	EXPECT_TRUE(movement->GetScriptRunsWaypointActions());

	object->SetVar<bool>(u"Set.SuspendLuaMovementAI", true);
	script->OnStartup(object.get());
	EXPECT_FALSE(movement->GetScriptRunsWaypointActions());

	auto* const plain = Attach("L_PlainArrive", "function onArrived(self, msg) end\n");
	ASSERT_NE(plain, nullptr);
	object->SetVar<bool>(u"Set.SuspendLuaMovementAI", false);
	plain->OnStartup(object.get());
	EXPECT_FALSE(movement->GetScriptRunsWaypointActions());
}

// LEVEL:GetPathWaypoints(name): 1-based waypoints of the level path, each { pos, rot }; an unknown path gives back
// its name
TEST_F(LuaMessageTests, GetPathWaypointsListsThePath) {
	ASSERT_NE(Game::zoneManager->GetZone(), nullptr);
	Path path{};
	path.pathName = "LuaWaypoints";
	path.pathType = PathType::Movement;
	for (int32_t i = 0; i < 3; i++) {
		auto& waypoint = path.pathWaypoints.emplace_back();
		waypoint.position = NiPoint3(static_cast<float>(i), 2.0f, -3.0f);
		waypoint.rotation = NiQuaternion(0.5f, 0.5f, 0.5f, 0.5f);
	}
	path.waypointCount = 3;
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);
	auto* const script = Attach("L_PathWaypoints", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local wps = LEVEL:GetPathWaypoints("LuaWaypoints")
self:SetVar("count", #wps)
self:SetVar("third", wps[3].pos.x .. "," .. wps[3].pos.y .. "," .. wps[3].pos.z .. "," .. wps[3].rot.w)
self:SetVar("missing", LEVEL:GetPathWaypoints("NoSuchPath") == "NoSuchPath")
)");
	EXPECT_EQ(object->GetVar<uint64_t>(u"count"), 3u);
	EXPECT_EQ(object->GetVar<std::u16string>(u"third"), u"2,2,-3,0.5");
	EXPECT_TRUE(object->GetVar<bool>(u"missing"));
}

// GetVersioningInfo: not an internal build, release 1.10; UseStateMachine makes the script component's state
// machine once
TEST_F(LuaMessageTests, VersioningInfoAndStateMachine) {
	object->RegisterMsg(&Entity::MsgGetVersioningInfo);
	auto* const script = Attach("L_Versioning", "x = 1\n");
	ASSERT_NE(script, nullptr);
	auto* const scriptComponent = object->GetComponent<ScriptComponent>();
	ASSERT_NE(scriptComponent, nullptr);
	EXPECT_FALSE(scriptComponent->UsesStateMachine());
	Call(*script, R"(
local info = self:GetVersioningInfo()
self:SetVar("internal", info.bIsInternal)
self:SetVar("release", info.iMajorRelease .. "/" .. info.iVersionRelease)
self:UseStateMachine{}
self:UseStateMachine()
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(object->GetVar<bool>(u"internal"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"release"), u"1/10");
	EXPECT_TRUE(scriptComponent->UsesStateMachine());
}

// SetActivityParams sets the player limit and the active flag only with their modify flags; UpdateActivityLeaderboard
// saves the user's first three activity values
TEST_F(LuaMessageTests, ActivityParamsAndLeaderboardUpdate) {
	auto* const activity = object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_ActivityParams", "x = 1\n");
	ASSERT_NE(script, nullptr);
	auto& saved = static_cast<TestSQLDatabase*>(Database::Get())->m_SavedScores;
	saved.clear();
	Call(*script, R"(
self:SetActivityParams{ maxUsers = 5, activityActive = true }
)");
	EXPECT_EQ(activity->GetMaxUsers(), -1);
	EXPECT_FALSE(activity->IsActivityActive());
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
self:SetActivityParams{ modifyMaxUsers = true, maxUsers = 1, modifyActivityActive = true, activityActive = true }
self:AddActivityUser{ userID = player }
self:AddActivityUser{ userID = other }
self:SetActivityUserData{ userID = player, typeIndex = 0, value = 12 }
self:SetActivityUserData{ userID = player, typeIndex = 2, value = 3 }
self:UpdateActivityLeaderboard{ userID = player }
self:UpdateActivityLeaderboard{ userID = other }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(activity->GetMaxUsers(), 1);
	EXPECT_TRUE(activity->IsActivityActive());
	// The limit of 1 kept the other out: only the player's score is saved
	ASSERT_EQ(saved.size(), 1u);
	EXPECT_EQ(saved[0].player, PLAYER);
	EXPECT_EQ(saved[0].activity, static_cast<uint32_t>(activity->GetActivityID()));
	EXPECT_FLOAT_EQ(saved[0].score.primaryScore, 12.0f);
	EXPECT_FLOAT_EQ(saved[0].score.secondaryScore, 0.0f);
	EXPECT_FLOAT_EQ(saved[0].score.tertiaryScore, 3.0f);
}

// RequestActivitySummaryLeaderboardData from a script: the leaderboard goes to the "user" player, else to the
// object it is sent to when that is a player, else to target; nothing when none is a player
TEST_F(LuaMessageTests, ScriptLeaderboardRequestGoesToThePlayer) {
	auto* const script = Attach("L_Leaderboard", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:RequestActivitySummaryLeaderboardData{ user = player, target = self, queryType = 7, gameID = 5 }
player:RequestActivitySummaryLeaderboardData{ target = self, queryType = 1, gameID = 5 }
self:RequestActivitySummaryLeaderboardData{ target = player, gameID = 5 }
self:RequestActivitySummaryLeaderboardData{ gameID = 5 }
self:RequestActivitySummaryLeaderboardData{ user = self, target = player, gameID = 5 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto ids = GameMessageTestUtils::SentGameMessageIds(sent);
	ASSERT_EQ(ids.size(), 3u);
	for (uint32_t i = 0; i < sent.size(); i++) {
		EXPECT_EQ(ids[i], MessageType::Game::SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA);
		EXPECT_EQ(sent[i].sysAddr, ClientAddress());
	}
}

// GetParentObj, GetRebuildState, GetPossessor, GetMaxArmor and GetObjectDirectionVectors answer from the object's
// own state; SetArmor and SetFaction change the destroyable
TEST_F(LuaMessageTests, ObjectGettersAndArmorFaction) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS WorldConfig (pegravityvalue REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	EntityInfo childInfo{};
	childInfo.lot = 4321;
	Entity child(1152921504606847080, childInfo, nullptr, object.get());
	child.RegisterMsg(&Entity::MsgGetParentObj);
	Game::entityManager->_addEntity(&child);
	object->RegisterMsg(&Entity::MsgGetParentObj);
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxArmor(40.0f);
	object->AddComponent<QuickBuildComponent>(-1)->SetState(eQuickBuildState::COMPLETED);
	object->AddComponent<SimplePhysicsComponent>(-1)->SetRotation(QuatUtils::AxisAngle(NiPoint3(0.0f, 1.0f, 0.0f), glm::half_pi<float>()));
	auto* const possessable = object->AddComponent<PossessableComponent>(-1);
	possessable->SetPossessor(PLAYER);
	auto* const script = Attach("L_Getters", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local child = GAMEOBJ:GetObjectByID('1152921504606847080')
self:SetVar("parent", child:GetParentObj().objIDParent:GetID())
self:SetVar("noParent", not self:GetParentObj().objIDParent:Exists())
self:SetVar("rebuild", self:GetRebuildState{}.iState)
self:SetVar("possessor", self:GetPossessor().possessorID:GetID())
self:SetVar("maxArmor", self:GetMaxArmor{}.armor)
local dirs = self:GetObjectDirectionVectors()
self:SetVar("dirs", string.format("%.2f,%.2f|%.2f,%.2f|%.2f", dirs.forward.x, dirs.forward.z, dirs.right.x, dirs.right.z, dirs.left.z + dirs.backward.x + dirs.up.y + dirs.down.y))
self:SetArmor{ armor = 25 }
self:SetFaction{ faction = 4 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::string>(u"parent"), std::to_string(OBJECT));
	EXPECT_TRUE(object->GetVar<bool>(u"noParent"));
	EXPECT_EQ(object->GetVar<uint64_t>(u"rebuild"), static_cast<uint64_t>(eQuickBuildState::COMPLETED));
	EXPECT_EQ(object->GetVar<std::string>(u"possessor"), std::to_string(PLAYER));
	EXPECT_EQ(object->GetVar<uint64_t>(u"maxArmor"), 40u);
	// A quarter turn about up: forward is +x, right is -z
	EXPECT_EQ(object->GetVar<std::u16string>(u"dirs"), u"1.00,0.00|0.00,-1.00|0.00");
	EXPECT_EQ(destroyable->GetArmor(), 25);
	EXPECT_EQ(destroyable->GetFactionIDs(), std::vector<int32_t>{ 4 });
	Game::entityManager->_removeEntity(child.GetObjectID());
}

// Resurrect brings a dead object back (every client sees Resurrect); ActivityStart marks the activity active and
// tells the clients; ServerSetUserCtrlCompPause goes to the player's own client only
TEST_F(LuaMessageTests, ResurrectActivityStartAndUserPause) {
	auto* const activity = object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_Resurrect", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:Resurrect{ bRezImmediately = true }
self:ActivityStart{}
player:ServerSetUserCtrlCompPause{ bPaused = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(activity->IsActivityActive());
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::Resurrect resurrect;
	resurrect.target = OBJECT;
	resurrect.bRezImmediately = true;
	EXPECT_PACKET_EQ(StructPacket(resurrect), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::ActivityStart start;
	start.target = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(start), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::ServerSetUserCtrlCompPause pause;
	pause.target = PLAYER;
	pause.bPaused = true;
	EXPECT_PACKET_EQ(StructPacket(pause), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, ClientAddress());
}

// CheckListOfPreconditionsFromLua: groups at ";" all pass, "|" alternatives one; the first failing group names its
// first precondition. CheckPrecondition checks one and says its type.
TEST_F(LuaMessageTests, PreconditionChecksFromLua) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER);");
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (98701, 10, NULL, 1, 255);");
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (98702, 2, '6086', 3, 255);");
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (98703, 2, '1234', 1, 255);");
	object->RegisterMsg(&Entity::MsgCheckListOfPreconditionsFromLua);
	object->RegisterMsg(&Entity::MsgCheckPrecondition);
	auto* const script = Attach("L_Preconditions", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local list = self:CheckListOfPreconditionsFromLua{ PreconditionsToCheck = "98702|98701;98703", requestingID = self }
self:SetVar("list", tostring(list.bPass) .. "," .. list.FailedPreconditionID .. "," .. list.TargetLOT .. "," .. list.TargetAmount .. "," .. list.iPreconditionType)
self:SetVar("passes", self:CheckListOfPreconditionsFromLua{ PreconditionsToCheck = "98702|98701" }.bPass)
local one = self:CheckPrecondition{ PreconditionID = 98702 }
self:SetVar("one", tostring(one.bPass) .. "," .. one.iPreconditionType .. "," .. one.TargetLOT .. "," .. one.TargetAmount)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"list"), u"false,98703,1234,1,-1");
	EXPECT_TRUE(object->GetVar<bool>(u"passes"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"one"), u"false,2,6086,3");
}

// DropLoot: the owner's server side hears the drop (so its pickup is honoured) under the lootID from
// GAMEOBJ:GenerateSpawnedID, and the owner's own client gets DropClientLoot
TEST_F(LuaMessageTests, DropLootRegistersAndTellsTheOwner) {
	std::vector<GameMessages::DropClientLoot> heard;
	player->RegisterMsg(MessageType::Game::DROP_CLIENT_LOOT, [&heard](GameMessages::GameMsg& msg) {
		heard.push_back(static_cast<GameMessages::NetGameMsgEvent<GameMessages::DropClientLoot>&>(msg).msg);
		return true;
	});
	auto* const script = Attach("L_DropLoot", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local id = GAMEOBJ:GenerateSpawnedID()
self:SetVar("lootID", id)
self:DropLoot{ owner = player, lootID = id, itemTemplate = 935, sourceObj = self, bUsePosition = true,
	spawnPosition = { x = 1, y = 2, z = 3 }, finalPosition = { x = 4, y = 2, z = 6 } }
self:DropLoot{ owner = player, itemTemplate = 0 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	// A small ID is kept as a number var
	const std::optional<LWOOBJID> lootID = static_cast<LWOOBJID>(object->GetVar<uint64_t>(u"lootID"));
	ASSERT_NE(*lootID, LWOOBJID_EMPTY);
	ASSERT_EQ(heard.size(), 1u);
	EXPECT_EQ(heard[0].lootID, *lootID);
	EXPECT_EQ(heard[0].item, 935);
	EXPECT_EQ(heard[0].count, 1);
	EXPECT_EQ(heard[0].ownerID, PLAYER);
	EXPECT_EQ(heard[0].sourceID, OBJECT);
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::DropClientLoot expected;
	expected.target = PLAYER;
	expected.ownerID = PLAYER;
	expected.sourceID = OBJECT;
	expected.item = 935;
	expected.count = 1;
	expected.lootID = *lootID;
	expected.bUsePosition = true;
	expected.spawnPos = NiPoint3(1.0f, 2.0f, 3.0f);
	expected.finalPosition = NiPoint3(4.0f, 2.0f, 6.0f);
	EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
}

// RequestActivityEnter from a script: the activity takes the user, starts with bStart (ActivityStart to every
// client), and the object's script hears onRequestActivityEnter; AddItemToInventory and TransferToZone read their keys
TEST_F(LuaMessageTests, RequestActivityEnterAndInventoryZoneRequests) {
	auto* const activity = object->AddComponent<ScriptedActivityComponent>(-1);
	std::vector<std::string> heard;
	player->RegisterMsg(MessageType::Game::ADD_ITEM_TO_INVENTORY, [&heard](GameMessages::GameMsg& msg) {
		auto& add = static_cast<GameMessages::AddItemToInventory&>(msg);
		heard.push_back("add " + std::to_string(add.iObjTemplate) + "x" + std::to_string(add.itemCount) + (add.bMailItemsIfInvFull ? " mail" : ""));
		add.wasAdded = true;
		add.itemsTotal = 4;
		return true;
	});
	auto* const script = Attach("L_ActivityEnter", R"(
function onRequestActivityEnter(self, msg)
	self:SetVar("entered", msg.userID:GetID() .. "," .. tostring(msg.bStart))
end
)");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:RequestActivityEnter{ bStart = true, userID = player }
self:SetVar("exists", self:ActivityUserExists{ userID = player }.bExists)
local added = player:AddItemToInventory{ iObjTemplate = 6086, itemCount = 2, bMailItemsIfInvFull = true }
self:SetVar("added", tostring(added.wasAdded) .. "," .. added.itemsTotal)
self:TransferToZone{ zoneID = 1200 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"entered"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + ",true"));
	EXPECT_TRUE(object->GetVar<bool>(u"exists"));
	EXPECT_TRUE(activity->IsActivityActive());
	EXPECT_EQ(heard, std::vector<std::string>{ "add 6086x2 mail" });
	EXPECT_EQ(object->GetVar<std::u16string>(u"added"), u"true,4");
	// ActivityStart to everyone; the transfer of a non-player does nothing
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::ActivityStart start;
	start.target = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(start), PacketTestUtils::FromCapture(sent[0]));
}

// The script state machine (state.lua's calls): before AddMessage begins it, SetState and messages are refused;
// SetState runs the old state's onExit (once one was entered) and the new one's onEnter, clearing the sub-state
// without its onExit; a message goes to the sub-state's table, then the state's, then the global function. A message
// only a state handles is heard once AddMessage names it.
TEST_F(LuaMessageTests, StateMachineDispatch) {
	auto* const script = Attach("L_StateMachine", R"(
trace = ""
function note(text) trace = trace .. text .. ";" end
StateA = {
	onEnter = function(self) note("enterA") end,
	onExit = function(self) note("exitA") end,
	onTimerDone = function(self, msg) note("A:" .. msg.name) end,
	onNotifyObject = function(self, msg) note("A:notify " .. msg.name) end,
}
StateB = {
	onEnter = function(self) note("enterB") end,
	onExit = function(self) note("exitB") end,
}
SubB1 = {
	onEnter = function(self) note("enterB1") end,
	onExit = function(self) note("exitB1") end,
	onTimerDone = function(self, msg) note("B1:" .. msg.name) end,
}
function onTimerDone(self, msg) note("G:" .. msg.name) end
)");
	ASSERT_NE(script, nullptr);
	auto* const scriptComponent = object->GetComponent<ScriptComponent>();
	const auto timer = [this](const std::string& name) {
		GameMessages::TimerDone done;
		done.target = OBJECT;
		done.name = name;
		object->HandleMsg(done);
	};
	Call(*script, R"(
self:UseStateMachine{}
self:AddState{ functionName = "StateA", stateName = "A" }
self:AddState{ functionName = "StateB", stateName = "B" }
self:AddSubState{ functionName = "SubB1", subStateName = "B1" }
self:SetState{ stateName = "A" }
)");
	timer("t0");
	Call(*script, R"(
self:AddMessage{ messageName = "onTimerDone:onNotifyObject:onTimerDone:onNoSuchThing" }
self:SetState{ stateName = "A" }
)");
	timer("t1");
	Call(*script, R"(
self:NotifyObject{ name = "hi" }
self:SetState{ stateName = "B" }
self:SetSubState{ subStateName = "B1" }
)");
	timer("t2");
	Call(*script, R"(
self:SetState{ stateName = "Nope" }
self:SetSubState{ subStateName = "Nope" }
self:SetState{ stateName = "B" }
)");
	timer("t3");
	Call(*script, "self:SetVar(\"trace\", trace)\n");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"trace"), u"enterA;A:t1;A:notify hi;exitA;enterB;enterB1;B1:t2;exitB;enterB;G:t3;");
	ASSERT_NE(scriptComponent->GetStateMachine(), nullptr);
	EXPECT_TRUE(scriptComponent->GetStateMachine()->begun);
	EXPECT_EQ(scriptComponent->GetStateMachine()->messages, (std::vector<std::string>{ "NoSuchThing", "NotifyObject", "TimerDone" }));
}

// BouncePlayer is not sent to clients; PlayCinematic goes to the player's own client; PropertyGetState answers with
// the zone's property (none here); GAMEOBJ:GetControlledID() is no object on a server
TEST_F(LuaMessageTests, BounceCinematicPropertyAndControlledID) {
	auto* const script = Attach("L_Cinematic", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetVar("bounced", player:BouncePlayer{ niDestPt = { x = 1, y = 2, z = 3 }, fSpeed = 10, ObjIDBouncer = self }.bounceSuccess)
player:PlayCinematic{ pathName = "binoc_1", leadIn = 0.5, lockPlayer = false, bSendServerNotify = true }
local state = self:PropertyGetState{}
self:SetVar("rented", state.rented)
self:SetVar("owner", state.ownerID:GetID() == "0")
self:SetVar("controlled", GAMEOBJ:GetControlledID():Exists())
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(object->GetVar<bool>(u"bounced"));
	EXPECT_FALSE(object->GetVar<bool>(u"rented"));
	EXPECT_TRUE(object->GetVar<bool>(u"owner"));
	EXPECT_FALSE(object->GetVar<bool>(u"controlled"));
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::PlayCinematic cinematic;
	cinematic.target = PLAYER;
	cinematic.pathName = u"binoc_1";
	cinematic.leadIn = 0.5f;
	cinematic.lockPlayer = false;
	cinematic.bSendServerNotify = true;
	EXPECT_PACKET_EQ(StructPacket(cinematic), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
}

// AddObjectToGroup joins a group once, by its whole name (no ';' split); RemoveObjectFromGroup leaves it; an empty
// name does nothing
TEST_F(LuaMessageTests, GroupsFromLua) {
	object->RegisterMsg(&Entity::MsgAddObjectToGroup);
	object->RegisterMsg(&Entity::MsgRemoveObjectFromGroup);
	auto* const script = Attach("L_Groups", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:AddObjectToGroup{ group = "Team1" }
self:AddObjectToGroup{ group = "a;b" }
self:AddObjectToGroup{ group = "Team1" }
self:AddObjectToGroup{ group = "" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetGroups(), (std::vector<std::string>{ "Team1", "a;b" }));
	Call(*script, R"(
self:RemoveObjectFromGroup{ group = "Team1" }
self:RemoveObjectFromGroup{ group = "NotIn" }
)");
	EXPECT_EQ(object->GetGroups(), std::vector<std::string>{ "a;b" });
}

// GetWaypointPos: 1-based position, nil outside the path; GetCinematicInfo: the camera path's time added up, the name
// back for an unknown path; GetSystemTime: the game clock in ms and the frame delta
TEST_F(LuaMessageTests, WaypointPosCinematicInfoAndSystemTime) {
	ASSERT_NE(Game::zoneManager->GetZone(), nullptr);
	Path path{};
	path.pathName = "LuaCam";
	path.pathType = PathType::Camera;
	for (int32_t i = 0; i < 3; i++) {
		auto& waypoint = path.pathWaypoints.emplace_back();
		waypoint.position = NiPoint3(static_cast<float>(i), 5.0f, 6.0f);
		waypoint.camera.time = 1.5f;
	}
	path.waypointCount = 3;
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);
	Game::entityManager->UpdateEntities(0.25f);
	const auto clock = Game::entityManager->GetGameTime();
	auto* const script = Attach("L_WaypointPos", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local pos = GAMEOBJ:GetWaypointPos("LuaCam", 2)
self:SetVar("pos", pos.x .. "," .. pos.y .. "," .. pos.z)
self:SetVar("past", GAMEOBJ:GetWaypointPos("LuaCam", 4) == nil and GAMEOBJ:GetWaypointPos("LuaCam", 0) == nil)
self:SetVar("unknown", GAMEOBJ:GetWaypointPos("NoSuchPath", 1) == nil)
self:SetVar("time", LEVEL:GetCinematicInfo("LuaCam"))
self:SetVar("noCam", LEVEL:GetCinematicInfo("NoSuchCam") == "NoSuchCam")
local ms, delta = GAMEOBJ:GetSystemTime()
self:SetVar("clock", ms .. "|" .. delta)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"pos"), u"1,5,6");
	EXPECT_TRUE(object->GetVar<bool>(u"past"));
	EXPECT_TRUE(object->GetVar<bool>(u"unknown"));
	EXPECT_EQ(object->GetVar<double>(u"time"), 4.5);
	EXPECT_TRUE(object->GetVar<bool>(u"noCam"));
	const auto text = GeneralUtils::UTF16ToWTF8(object->GetVar<std::u16string>(u"clock"));
	EXPECT_EQ(text.substr(text.find('|')), "|0.25");
	EXPECT_NEAR(std::stod(text.substr(0, text.find('|'))), clock * 1000.0, 0.01);
}

// GetObjectsInPhysicsBounds: the objects inside the phantom in ascending ID order (gone ones left out), none without
// a phantom; GetMaxImagination: an integer; GetImagination: the current imagination
TEST_F(LuaMessageTests, PhysicsBoundsAndMaxImagination) {
	auto* const script = Attach("L_Bounds", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetVar("none", #self:GetObjectsInPhysicsBounds().objects))");
	EXPECT_EQ(object->GetVar<uint64_t>(u"none"), 0u);

	object->SetVar<bool>(u"create_physics", true);
	object->SetVar<int32_t>(u"primitiveModelType", 1);
	object->SetVar<float>(u"primitiveModelValueX", 4.0f);
	object->SetVar<float>(u"primitiveModelValueY", 4.0f);
	object->SetVar<float>(u"primitiveModelValueZ", 4.0f);
	auto* const phantom = object->AddComponent<PhantomPhysicsComponent>(-1);
	phantom->LoadConfigData();
	ASSERT_NE(phantom->GetdpEntity(), nullptr);
	dpWorld::AddEntity(phantom->GetdpEntity());
	dpEntity otherBody(OTHER, 1.0f);
	dpEntity playerBody(PLAYER, 1.0f);
	dpEntity goneBody(0x1000000000000099LL, 1.0f);
	phantom->GetdpEntity()->CheckCollision(&otherBody);
	phantom->GetdpEntity()->CheckCollision(&goneBody);
	phantom->GetdpEntity()->CheckCollision(&playerBody);
	ASSERT_EQ(phantom->GetdpEntity()->GetCurrentlyCollidingObjects().size(), 3u);
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxImagination(12.75f);
	destroyable->SetImagination(7);
	Call(*script, R"(
local objects = self:GetObjectsInPhysicsBounds().objects
self:SetVar("inside", #objects .. "," .. objects[1]:GetID() .. "," .. objects[2]:GetID())
self:SetVar("maxImagination", self:GetMaxImagination{}.imagination)
self:SetVar("imagination", self:GetImagination{}.imagination)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"inside"), GeneralUtils::ASCIIToUTF16("2," + std::to_string(PLAYER) + "," + std::to_string(OTHER)));
	EXPECT_EQ(object->GetVar<uint64_t>(u"maxImagination"), 12u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"imagination"), 7u);
}

// A request the script answers: onGetActivityPoints fills the msg and returns it, and the asker gets its keys
TEST_F(LuaMessageTests, ScriptAnswersGetActivityPoints) {
	auto* const script = Attach("L_Points", R"(
function onGetActivityPoints(self, msg)
	msg.points = 25 + msg.optionalModifier
	msg.addTime = 3
	return msg
end
)");
	ASSERT_NE(script, nullptr);
	auto* const component = object->GetComponent<ScriptComponent>();
	ASSERT_TRUE(component->HandlesMessage(MessageType::Game::GET_ACTIVITY_POINTS));
	GameMessages::GetActivityPoints points;
	points.target = OBJECT;
	points.optionalModifier = 0.5f;
	object->HandleMsg(points);
	EXPECT_EQ(points.points, 25.5f);
	EXPECT_EQ(points.addTime, 3.0f);
	Call(*script, R"(
local answer = self:GetActivityPoints{ optionalModifier = 1 }
self:SetVar("points", answer.points .. "," .. answer.addTime)
)");
	EXPECT_EQ(object->GetVar<std::u16string>(u"points"), u"26,3");
}

// Pets: a wild pet's state bits and ability object; the player's pet that is out; NotifyPet tells every client
// ClientNotifyPet from the object it is sent to
TEST_F(LuaMessageTests, PetQueriesAndNotifyPet) {
	auto* const pet = object->AddComponent<PetComponent>(-1);
	pet->SetStatus(PetComponent::PET_STATE_AT_ABILITY_OBJECT);
	auto* const control = player->AddComponent<PetControlComponent>(-1);
	control->SetActivePet(OBJECT);
	auto* const script = Attach("L_Pets", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local isPet = self:GetIsPet()
self:SetVar("isPet", tostring(isPet.bIsPet) .. "," .. tostring(isPet.bIsWild) .. "," .. tostring(isPet.OwnerID:GetID() == "0"))
self:SetVar("playerIsPet", player:GetIsPet().bIsPet)
self:SetVar("wild", self:IsPetWild().bIsPetWild)
self:SetVar("states", tostring(self:GetPetHasState{ iStateType = 6 }.bHasState) .. "," .. tostring(self:GetPetHasState{ iStateType = 5 }.bHasState))
self:SetVar("ability", self:GetPetAbilityObject{}.bHasAbilityObj)
self:SetVar("petID", player:GetPetID().objID:GetID())
self:NotifyPet{ ObjIDSource = player, ObjToNotifyPetAbout = self, iPetNotificationType = 12 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"isPet"), u"true,true,true");
	EXPECT_FALSE(object->GetVar<bool>(u"playerIsPet"));
	EXPECT_TRUE(object->GetVar<bool>(u"wild"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"states"), u"true,false");
	EXPECT_FALSE(object->GetVar<bool>(u"ability"));
	EXPECT_EQ(object->GetVar<std::string>(u"petID"), std::to_string(OBJECT));
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::ClientNotifyPet notify;
	notify.target = OBJECT;
	notify.ObjIDSource = PLAYER;
	notify.iPetNotificationType = 12;
	EXPECT_PACKET_EQ(StructPacket(notify), PacketTestUtils::FromCapture(sent[0]));
}

// DisplayTooltip and ShowActivityCountdown go to the player's own client, PlayEmbeddedEffectOnAllClientsNearObject to
// every client
TEST_F(LuaMessageTests, TooltipCountdownAndEmbeddedEffect) {
	auto* const script = Attach("L_Tooltip", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:DisplayTooltip{ bShow = true, NoRevive = true, strText = "Wait", id = "PropTut", iTime = 3000, strImageName = "img" }
player:ShowActivityCountdown{ bPlayCountdownSound = true, sndName = "beep", stateToPlaySoundOn = 2 }
self:PlayEmbeddedEffectOnAllClientsNearObject{ radius = 20, fromObjectID = self, effectName = "cast" }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::DisplayTooltip tooltip;
	tooltip.target = PLAYER;
	tooltip.show = true;
	tooltip.noRevive = true;
	tooltip.text = u"Wait";
	tooltip.id = u"PropTut";
	tooltip.time = 3000;
	tooltip.imageName = u"img";
	EXPECT_PACKET_EQ(StructPacket(tooltip), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::ShowActivityCountdown countdown;
	countdown.target = PLAYER;
	countdown.bPlayCountdownSound = true;
	countdown.sndName = u"beep";
	countdown.stateToPlaySoundOn = 2;
	EXPECT_PACKET_EQ(StructPacket(countdown), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
	GameMessages::PlayEmbeddedEffectOnAllClientsNearObject effect;
	effect.target = OBJECT;
	effect.radius = 20.0f;
	effect.fromObjectID = OBJECT;
	effect.effectName = u"cast";
	EXPECT_PACKET_EQ(StructPacket(effect), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// A client's NotifyPet to a pet is relayed to every client as ClientNotifyPet (any client's, for a wild pet)
TEST_F(LuaMessageTests, ClientNotifyPetIsRelayed) {
	auto* const pet = object->AddComponent<PetComponent>(-1);
	GameMessages::NetGameMsgEvent<GameMessages::NotifyPet> event;
	event.target = OBJECT;
	event.msg.target = OBJECT;
	event.msg.ObjIDSource = PLAYER;
	event.msg.ObjToNotifyPetAbout = OTHER;
	event.msg.iPetNotificationType = 7;
	event.sysAddr = ClientAddress();
	event.sender = player.get();
	const auto sent = PacketTestUtils::Capture([&] { EXPECT_TRUE(pet->MsgNotifyPet(event)); });
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::ClientNotifyPet notify;
	notify.target = OBJECT;
	notify.ObjIDSource = PLAYER;
	notify.iPetNotificationType = 7;
	EXPECT_PACKET_EQ(StructPacket(notify), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	event.sender = other.get();
	// A wild pet: another player's counts too
	const auto wildSent = PacketTestUtils::Capture([&] { EXPECT_TRUE(pet->MsgNotifyPet(event)); });
	EXPECT_EQ(wildSent.size(), 1u);
}

// SetStatusImmunity pushes the immunities on the destroyable (the owner's client told); GoToWaypoint reaches the
// object's handlers; GetItemOwner is the owner override's owner; RequestActivityExit reaches onRequestActivityExit
TEST_F(LuaMessageTests, StatusImmunityWaypointOwnerAndActivityExit) {
	auto* const destroyable = player->AddComponent<DestroyableComponent>(-1);
	std::string heard;
	object->RegisterMsg(MessageType::Game::GO_TO_WAYPOINT, [&heard](GameMessages::GameMsg& msg) {
		auto& go = static_cast<GameMessages::GoToWaypoint&>(msg);
		heard = std::to_string(go.iPathIndex) + "," + (go.bAllowPathingDirectionChange ? "t" : "f") + "," + (go.bStopAtWaypoint ? "t" : "f");
		return true;
	});
	object->RegisterMsg(&Entity::MsgGetItemOwner);
	other->RegisterMsg(&Entity::MsgGetItemOwner);
	object->SetOwnerOverride(PLAYER);
	auto* const script = Attach("L_Immunity", R"(
function onRequestActivityExit(self, msg)
	self:SetVar("exit", msg.userID:GetID() .. "," .. tostring(msg.bUserCancel))
end
)");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
player:SetStatusImmunity{ StateChangeType = "PUSH", bImmuneToPullToPoint = true, bImmuneToKnockback = true }
self:GoToWaypoint{ iPathIndex = 1, bAllowPathingDirectionChange = false }
self:SetVar("owner", self:GetItemOwner().ownerID:GetID() .. "," .. other:GetItemOwner{}.ownerID:GetID())
self:RequestActivityExit{ userID = player, bUserCancel = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(destroyable->GetImmuneToKnockback());
	EXPECT_TRUE(destroyable->GetImmuneToPullToPoint());
	EXPECT_FALSE(destroyable->GetImmuneToBasicAttack());
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::SetStatusImmunity immunity;
	immunity.target = PLAYER;
	immunity.StateChangeType = eStateChangeType::PUSH;
	immunity.bImmuneToKnockback = true;
	immunity.bImmuneToPullToPoint = true;
	EXPECT_PACKET_EQ(StructPacket(immunity), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	EXPECT_EQ(heard, "1,f,t");
	EXPECT_EQ(object->GetVar<std::u16string>(u"owner"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + "," + std::to_string(OTHER)));
	EXPECT_EQ(object->GetVar<std::u16string>(u"exit"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + ",true"));
}

// The messages the original scripts listen for reach on<Name> with the client's keys: Use, Die, RebuildNotifyState,
// PlayerLoaded, FireEventServerSide, MessageBoxRespond, OffCollisionPhantom, MissionDialogueOK, OnHit, HitOrHealResult
// (the ones the script alone hears come through ScriptComponent::Forward, as their senders do)
TEST_F(LuaMessageTests, ScriptHandlersHearTheirMessages) {
	auto* const script = Attach("L_Handlers", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onUse(self, msg) note(self, "use " .. msg.user:GetID() .. " " .. msg.targetObject:GetID()) end
function onDie(self, msg) note(self, "die " .. msg.killerID:GetID() .. " " .. tostring(msg.bSpawnLoot)) end
function onRebuildNotifyState(self, msg) note(self, "rebuild " .. msg.iState .. " " .. msg.iPrevState .. " " .. msg.player:GetID()) end
function onPlayerLoaded(self, msg) note(self, "loaded " .. msg.playerID:GetID()) end
function onFireEventServerSide(self, msg) note(self, "fire " .. msg.args .. " " .. msg.param1 .. " " .. msg.senderID:GetID()) end
function onMessageBoxRespond(self, msg) note(self, "box " .. msg.iButton .. " " .. msg.identifier .. " " .. msg.userData) end
function onOffCollisionPhantom(self, msg) note(self, "off " .. msg.objectID:GetID()) end
function onMissionDialogueOK(self, msg) note(self, "dialogue " .. msg.missionID .. " " .. tostring(msg.bIsComplete) .. " " .. msg.iMissionState .. " " .. msg.responder:GetID()) end
function onOnHit(self, msg) note(self, "hit " .. msg.attacker:GetID()) end
function onHitOrHealResult(self, msg) note(self, "result " .. msg.attacker:GetID() .. " " .. msg.damage) end
)");
	ASSERT_NE(script, nullptr);
	for (const auto id : { MessageType::Game::REQUEST_USE, MessageType::Game::DIE, MessageType::Game::REBUILD_NOTIFY_STATE,
		MessageType::Game::PLAYER_LOADED, MessageType::Game::FIRE_EVENT_SERVER_SIDE, MessageType::Game::MESSAGE_BOX_RESPOND,
		MessageType::Game::OFF_COLLISION_PHANTOM, MessageType::Game::MISSION_DIALOGUE_OK, MessageType::Game::ON_HIT,
		MessageType::Game::HIT_OR_HEAL_RESULT }) {
		EXPECT_TRUE(object->GetComponent<ScriptComponent>()->HandlesMessage(id)) << static_cast<uint32_t>(id);
	}
	const std::string p = std::to_string(PLAYER), o = std::to_string(OBJECT), x = std::to_string(OTHER);
	object->OnUse(player.get());
	GameMessages::NetGameMsgEvent<GameMessages::Die> die;
	die.target = OBJECT;
	die.msg.target = OBJECT;
	die.msg.killerID = PLAYER;
	object->HandleMsg(die);
	GameMessages::NetGameMsgEvent<GameMessages::RebuildNotifyState> rebuild;
	rebuild.target = OBJECT;
	rebuild.msg.state = eQuickBuildState::COMPLETED;
	rebuild.msg.prevState = eQuickBuildState::BUILDING;
	rebuild.msg.player = PLAYER;
	object->HandleMsg(rebuild);
	GameMessages::NetGameMsgEvent<GameMessages::PlayerLoaded> loaded;
	loaded.target = OBJECT;
	loaded.msg.playerID = PLAYER;
	ScriptComponent::Forward(*object, loaded);
	GameMessages::NetGameMsgEvent<GameMessages::FireEventServerSide> fire;
	fire.target = OBJECT;
	fire.msg.args = u"go";
	fire.msg.param1 = 4;
	fire.msg.senderID = OTHER;
	ScriptComponent::Forward(*object, fire);
	GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond> box;
	box.target = OBJECT;
	box.msg.iButton = 1;
	box.msg.identifier = u"ok";
	box.msg.userData = u"data";
	box.sender = player.get();
	object->HandleMsg(box);
	GameMessages::OffCollisionPhantom off;
	off.other = other.get();
	object->HandleMsg(off);
	GameMessages::NetGameMsgEvent<GameMessages::MissionDialogueOK> dialogue;
	dialogue.target = OBJECT;
	dialogue.msg.missionID = 173;
	dialogue.msg.bIsComplete = true;
	dialogue.msg.iMissionState = eMissionState::READY_TO_COMPLETE;
	dialogue.msg.responder = PLAYER;
	ScriptComponent::Forward(*object, dialogue);
	object->OnHit(other.get());
	object->OnHitOrHealResult(other.get(), 3);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto expected = "use " + p + " " + o + ";die " + p + " true;rebuild " + std::to_string(static_cast<int32_t>(eQuickBuildState::COMPLETED)) +
		" " + std::to_string(static_cast<int32_t>(eQuickBuildState::BUILDING)) + " " + p + ";loaded " + p + ";fire go 4 " + x +
		";box 1 ok data;off " + x + ";dialogue 173 true " + std::to_string(static_cast<int32_t>(eMissionState::READY_TO_COMPLETE)) + " " + p +
		";hit " + x + ";result " + x + " 3;";
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16(expected));
}

// GetFaction (the first and the list), GetArmor, GetCurrency, GetLinearVelocity; SetPosition moves the object;
// EnableCombatAIComponent and ClearThreatList reach the combat AI; Knockback goes to every client; RebuildReset is
// a method that does nothing without a quick build
TEST_F(LuaMessageTests, FactionArmorCurrencyPositionAndCombatAI) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"Factions (faction INTEGER, enemyList TEXT)",
		"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
		"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
		"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->SetFaction(4, true);
	destroyable->AddFaction(7, true);
	destroyable->SetMaxArmor(10.0f);
	destroyable->SetArmor(6);
	auto* const combat = object->AddComponent<BaseCombatAIComponent>(-1);
	object->AddComponent<SimplePhysicsComponent>(-1);
	player->GetComponent<CharacterComponent>()->SetCoins(1234, eLootSourceType::NONE);
	object->RegisterMsg(&Entity::MsgGetLinearVelocity);
	auto* const script = Attach("L_Faction", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local faction = self:GetFaction()
self:SetVar("faction", faction.faction .. "," .. #faction.factionList .. "," .. faction.factionList[2])
self:SetVar("armor", self:GetArmor().armor)
self:SetVar("coins", player:GetCurrency{}.currency)
self:SetVar("velocity", self:GetLinearVelocity().linVelocity.x)
self:SetVar("noFaction", GAMEOBJ:GetObjectByID('1152921504606847074'):GetFaction().faction)
self:SetPosition{ pos = { x = 1, y = 2, z = 3 }, bSetVarOnly = true }
self:EnableCombatAIComponent{ bEnable = false }
self:ClearThreatList()
self:Knockback{ vector = { x = 0, y = 30, z = 5 }, Caster = self }
self:RebuildReset{ bFail = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"faction"), u"4,2,7");
	EXPECT_EQ(object->GetVar<uint64_t>(u"armor"), 6u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"coins"), 1234u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"velocity"), 0u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"noFaction"), 0u);
	EXPECT_EQ(object->GetPosition(), NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_TRUE(combat->GetDistabled());
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::Knockback knockback;
	knockback.target = OBJECT;
	knockback.vector = NiPoint3(0.0f, 30.0f, 5.0f);
	knockback.Caster = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(knockback), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// SetStunImmunity pushes on the controllable physics; SetCurrency sets the player's coins; StartCelebrationEffect,
// ChangeIdleFlags and PreloadAnimation go on the wire (rerouteID: that player's client only)
TEST_F(LuaMessageTests, StunImmunityCurrencyCelebrationAndIdleFlags) {
	auto* const physics = player->AddComponent<ControllablePhysicsComponent>(-1);
	auto* const script = Attach("L_Stun", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:SetStunImmunity{ StateChangeType = "PUSH", bImmuneToStunAttack = true, bImmuneToStunMove = true }
player:StartCelebrationEffect{ rerouteID = player, celebrationID = 7 }
self:ChangeIdleFlags{ on = 9 }
self:PreloadAnimation{ animationID = "wave1", respondObjID = self }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(physics->GetImmuneToStunAttack());
	EXPECT_TRUE(physics->GetImmuneToStunMove());
	EXPECT_FALSE(physics->GetImmuneToStunJump());
	ASSERT_EQ(sent.size(), 4u);
	GameMessages::StartCelebrationEffect celebration;
	celebration.target = PLAYER;
	celebration.celebrationID = 7;
	EXPECT_PACKET_EQ(StructPacket(celebration), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
	GameMessages::ChangeIdleFlags idle;
	idle.target = OBJECT;
	idle.flagsOn = static_cast<eAnimationFlags>(9);
	EXPECT_PACKET_EQ(StructPacket(idle), PacketTestUtils::FromCapture(sent[2]));
	GameMessages::PreloadAnimation preload;
	preload.target = OBJECT;
	preload.animationID = u"wave1";
	preload.respondObjID = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(preload), PacketTestUtils::FromCapture(sent[3]));
	Call(*script, R"(GAMEOBJ:GetObjectByID('1152921504606847072'):SetCurrency{ currency = 4321 })");
	EXPECT_EQ(player->GetComponent<CharacterComponent>()->GetCoins(), 4321);
}

// PlayerDied, PlayerExit, RebuildStart, SkillEventFired, ShootingGalleryFire, PlayerReady and ZoneLoadedInfo reach
// their on<Name>
TEST_F(LuaMessageTests, ZoneAndActivityHandlersHearTheirMessages) {
	auto* const script = Attach("L_ZoneHandlers", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onPlayerDied(self, msg) note(self, "died " .. msg.playerID:GetID()) end
function onPlayerExit(self, msg) note(self, "exit " .. msg.playerID:GetID()) end
function onRebuildStart(self, msg) note(self, "start " .. msg.userID:GetID()) end
function onSkillEventFired(self, msg) note(self, "skill " .. msg.wsHandle .. " " .. msg.casterID:GetID()) end
function onShootingGalleryFire(self, msg) note(self, "shoot " .. msg.targetPos.x .. " " .. msg.w) end
function onPlayerReady(self, msg) note(self, "ready") end
function onZoneLoadedInfo(self, msg) note(self, "zone " .. msg.maxPlayersSoft) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::PlayerDied died;
	died.player = player.get();
	object->HandleMsg(died);
	GameMessages::PlayerExit exit;
	exit.player = player.get();
	object->HandleMsg(exit);
	GameMessages::RebuildStart start;
	start.user = player.get();
	object->HandleMsg(start);
	GameMessages::SkillEventFired skill;
	skill.caster = other.get();
	skill.message = "boom";
	object->HandleMsg(skill);
	GameMessages::NetGameMsgEvent<GameMessages::ShootingGalleryFire> shoot;
	shoot.target = OBJECT;
	shoot.msg.targetPos = NiPoint3(5.0f, 0.0f, 0.0f);
	ScriptComponent::Forward(*object, shoot);
	GameMessages::NetGameMsgEvent<GameMessages::PlayerReady> ready;
	ready.target = OBJECT;
	ScriptComponent::Forward(*object, ready);
	GameMessages::ZoneLoadedInfo zone;
	zone.maxPlayersSoft = 4;
	object->HandleMsg(zone);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const std::string p = std::to_string(PLAYER);
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16(
		"died " + p + ";exit " + p + ";start " + p + ";skill boom " + std::to_string(OTHER) + ";shoot 5 1;ready;zone 4;"));
}

// A player's use asks the used object CheckUseRequirements first: the script's answer bCanUse = false stops the use
TEST_F(LuaMessageTests, CheckUseRequirementsCanRefuseAUse) {
	auto* const script = Attach("L_CheckUse", R"(
function onCheckUseRequirements(self, msg)
	self:SetVar("asked", msg.objIDUser:GetID())
	if self:GetVar("locked") then msg.bCanUse = false end
	return msg
end
function onUse(self, msg) self:SetVar("used", (self:GetVar("used") or 0) + 1) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::NetGameMsgEvent<GameMessages::RequestUse> use;
	use.target = PLAYER;
	use.msg.target = PLAYER;
	use.msg.object = OBJECT;
	use.sysAddr = ClientAddress();
	use.sender = player.get();
	object->SetVar<bool>(u"locked", true);
	player->HandleMsg(use);
	EXPECT_EQ(object->GetVar<std::string>(u"asked"), std::to_string(PLAYER));
	EXPECT_FALSE(object->HasVar(u"used"));
	object->SetVar<bool>(u"locked", false);
	player->HandleMsg(use);
	EXPECT_EQ(object->GetVar<uint64_t>(u"used"), 1u);
	Call(*script, R"(self:SetVar("direct", tostring(self:CheckUseRequirements{ objIDUser = self }.bCanUse)))");
	EXPECT_EQ(object->GetVar<std::u16string>(u"direct"), u"true");
}

// DoCalculateActivityRating: the activity's script answers the rating (it starts as the instance's player count)
TEST_F(LuaMessageTests, ScriptCalculatesTheActivityRating) {
	auto* const script = Attach("L_Rating", R"(
function onDoCalculateActivityRating(self, msg)
	msg.outActivityRating = msg.fValue1 + msg.outActivityRating
	return msg
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::DoCalculateActivityRating rating;
	rating.target = OBJECT;
	rating.userID = PLAYER;
	rating.fValue1 = 40.0f;
	rating.outActivityRating = 2;
	object->HandleMsg(rating);
	EXPECT_EQ(rating.outActivityRating, 42);
	Call(*script, R"(self:SetVar("asked", self:DoCalculateActivityRating{ fValue1 = 5, outActivityRating = 1 }.outActivityRating))");
	EXPECT_EQ(object->GetVar<uint64_t>(u"asked"), 6u);
}

// A finished quick build calls the script's onRebuildComplete with the builder
TEST_F(LuaMessageTests, RebuildCompleteReachesTheScript) {
	auto* const script = Attach("L_RebuildComplete", R"(
function onRebuildComplete(self, msg)
	self:SetVar("built", msg.userID:GetID() .. "," .. msg.rebuildID:GetID() .. "," .. msg.fDuration)
end
)");
	ASSERT_NE(script, nullptr);
	script->OnQuickBuildComplete(object.get(), player.get());
	EXPECT_EQ(object->GetVar<std::u16string>(u"built"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + "," + std::to_string(OBJECT) + ",0"));
}

// ArrivedAtDesiredWaypoint, ChildRemoved, HasBeenCollected, PlatformAtLastWaypoint, ZonePropertyModelPlaced reach
// their on<Name>; onPlayerResurrected and onZonePropertyRented come from their script hooks
TEST_F(LuaMessageTests, PlatformChildPropertyAndResurrectHandlers) {
	auto* const script = Attach("L_MoreHandlers", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onArrivedAtDesiredWaypoint(self, msg) note(self, "wp " .. msg.iPathIndex) end
function onChildRemoved(self, msg) note(self, "child " .. msg.childID:GetID()) end
function onHasBeenCollected(self, msg) note(self, "collected " .. msg.playerID:GetID()) end
function onPlatformAtLastWaypoint(self, msg) note(self, "last") end
function onZonePropertyModelPlaced(self, msg) note(self, "placed " .. msg.playerID:GetID()) end
function onPlayerResurrected(self, msg) note(self, "rez " .. msg.playerID:GetID()) end
function onZonePropertyRented(self, msg) note(self, "rented " .. msg.playerID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ArrivedAtDesiredWaypoint arrived;
	arrived.waypoint = 3;
	object->HandleMsg(arrived);
	object->RegisterMsg(&Entity::MsgChildRemoved);
	GameMessages::ChildRemoved removed;
	removed.childID = OTHER;
	object->HandleMsg(removed);
	GameMessages::NetGameMsgEvent<GameMessages::HasBeenCollected> collected;
	collected.target = OBJECT;
	collected.msg.playerID = PLAYER;
	ScriptComponent::Forward(*object, collected);
	GameMessages::PlatformAtLastWaypoint last;
	object->HandleMsg(last);
	GameMessages::ZonePropertyModelPlaced placed;
	placed.player = player.get();
	object->HandleMsg(placed);
	script->OnPlayerResurrected(object.get(), player.get());
	script->OnZonePropertyRented(object.get(), player.get());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const std::string p = std::to_string(PLAYER);
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16(
		"wp 3;child " + std::to_string(OTHER) + ";collected " + p + ";last;placed " + p + ";rez " + p + ";rented " + p + ";"));
}

// SetLinearVelocity sets the physics' velocity; SetCurrentPath reaches the object's handlers; SetGravityScale goes to
// every client and SetUserCtrlCompPause to the player's own
TEST_F(LuaMessageTests, VelocityPathGravityAndUserPause) {
	object->AddComponent<SimplePhysicsComponent>(-1);
	std::string path;
	object->RegisterMsg(MessageType::Game::SET_CURRENT_PATH, [&path](GameMessages::GameMsg& msg) {
		auto& set = static_cast<GameMessages::SetCurrentPath&>(msg);
		path = set.pathName + "," + std::to_string(set.startPoint);
		return true;
	});
	auto* const script = Attach("L_Velocity", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetLinearVelocity{ linVelocity = { x = 1, y = 2, z = 3 } }
self:SetCurrentPath{ pathName = "Loop", startPoint = 2 }
self:SetGravityScale{ scale = 0.5 }
player:SetUserCtrlCompPause{ bPaused = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVelocity(), NiPoint3(1.0f, 2.0f, 3.0f));
	EXPECT_EQ(path, "Loop,2");
	ASSERT_EQ(sent.size(), 2u);
	GameMessages::SetGravityScale gravity;
	gravity.target = OBJECT;
	gravity.scale = 0.5f;
	EXPECT_PACKET_EQ(StructPacket(gravity), PacketTestUtils::FromCapture(sent[0]));
	GameMessages::SetUserCtrlCompPause pause;
	pause.target = PLAYER;
	pause.bPaused = true;
	EXPECT_PACKET_EQ(StructPacket(pause), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
}

// DropItems: iAmount drops of the item for the owner, each sent to the owner's client
TEST_F(LuaMessageTests, DropItemsDropsForTheOwner) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const script = Attach("L_DropItems", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:DropItems{ owner = player, itemTemplate = 6086, iAmount = 2, sourceObj = self }
self:DropItems{ owner = player, itemTemplate = 6086, iAmount = 0 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 2u);
	for (const auto& packet : sent) EXPECT_EQ(packet.sysAddr, ClientAddress());
}

// ActivityStateChangeRequest and NotifyPetTamingMinigame reach their on<Name> with the client's key names
TEST_F(LuaMessageTests, ActivityStateAndTamingHandlers) {
	auto* const script = Attach("L_StateTaming", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onActivityStateChangeRequest(self, msg) note(self, "state " .. msg.wsStringValue .. " " .. msg.iNumValue1 .. " " .. msg.iNumValue2) end
function onNotifyPetTamingMinigame(self, msg) note(self, "taming " .. msg.notifyType .. " " .. msg.PlayerTamingID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest> state;
	state.target = OBJECT;
	state.msg.stringValue = u"go";
	state.msg.value1 = 2;
	state.msg.value2 = 3;
	object->HandleMsg(state);
	GameMessages::NetGameMsgEvent<GameMessages::NotifyPetTamingMinigame> taming;
	taming.target = OBJECT;
	taming.msg.notifyType = static_cast<ePetTamingNotifyType>(1);
	taming.msg.PlayerTamingID = PLAYER;
	object->HandleMsg(taming);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("state go 2 3;taming 1 " + std::to_string(PLAYER) + ";"));
}

// ActivityStop and ActivityPause go to every client; SetPlayerAllowedRespawn to the player's own client only
TEST_F(LuaMessageTests, ActivityStopPauseAndAllowedRespawn) {
	auto* const script = Attach("L_StopPause", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:ActivityStop{ bExit = true, bUserCancel = true }
self:ActivityPause{ bPause = true }
player:SetPlayerAllowedRespawn{ dontPromptForRespawn = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::ActivityStop stop;
	stop.target = OBJECT;
	stop.bExit = true;
	stop.bUserCancel = true;
	EXPECT_PACKET_EQ(StructPacket(stop), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::ActivityPause pause;
	pause.target = OBJECT;
	pause.bPause = true;
	EXPECT_PACKET_EQ(StructPacket(pause), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::SetPlayerAllowedRespawn respawn;
	respawn.target = PLAYER;
	respawn.dontPromptForRespawn = true;
	EXPECT_PACKET_EQ(StructPacket(respawn), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, ClientAddress());
}

// GetInteractionDistance: the object's use distance (16 when its Objects row and config set none)
TEST_F(LuaMessageTests, GetInteractionDistanceFromAScript) {
	object->RegisterMsg(&Entity::MsgGetInteractionDistance);
	auto* const script = Attach("L_Reach", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetVar("reach", self:GetInteractionDistance{}.fDistance))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(object->GetInteractionDistance(), 16.0f);
	EXPECT_EQ(object->GetVar<uint64_t>(u"reach"), 16u);
}

// StartActivityTime (rerouted to the player's client), SetActiveProjectileSkill, SetSmashableParams and
// CancelSkillCast (every client)
TEST_F(LuaMessageTests, ActivityTimeProjectileSmashableAndCancelCast) {
	auto* const script = Attach("L_Cannon", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:StartActivityTime{ rerouteID = player, startTime = 30 }
self:SetActiveProjectileSkill{ skillID = 123 }
self:SetSmashableParams{ fExplodeFactor = 2.5 }
self:CancelSkillCast()
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 4u);
	GameMessages::StartActivityTime time;
	time.target = OBJECT;
	time.startTime = 30.0f;
	EXPECT_PACKET_EQ(StructPacket(time), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::SetActiveProjectileSkill skill;
	skill.target = OBJECT;
	skill.skillID = 123;
	EXPECT_PACKET_EQ(StructPacket(skill), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::SetSmashableParams smashable;
	smashable.target = OBJECT;
	smashable.fExplodeFactor = 2.5f;
	EXPECT_PACKET_EQ(StructPacket(smashable), PacketTestUtils::FromCapture(sent[2]));
	GameMessages::CancelSkillCast cancel;
	cancel.target = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(cancel), PacketTestUtils::FromCapture(sent[3]));
}

// AddPetState sets the pet's state bit iStateType (1 is the lowest), RemovePetState clears it
TEST_F(LuaMessageTests, AddAndRemovePetState) {
	auto* const pet = object->AddComponent<PetComponent>(-1);
	pet->SetStatus(0);
	auto* const script = Attach("L_PetState", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:AddPetState{ iStateType = 10 }
self:AddPetState{ iStateType = 9 }
self:RemovePetState{ iStateType = 9 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(pet->GetStatus(), 1u << 9);
}

// GetStoredConfigData: every stored config value by name, or with optionalKey only that one. SetVar values are
// the object's vars, not its stored config.
TEST_F(LuaMessageTests, GetStoredConfigDataFromAScript) {
	LwoNameValue config;
	config.Insert<std::u16string>(u"spawner_name", u"Dirt");
	config.Insert<int32_t>(u"Leg", 3);
	object->SetStoredConfigData(config);
	object->SetVar<int32_t>(u"Arm", 5);
	auto* const script = Attach("L_Config", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local all = self:GetStoredConfigData().configData
local leg = self:GetStoredConfigData{ optionalKey = "Leg" }.configData
local none = self:GetStoredConfigData{ optionalKey = "missing" }.configData
local arm = self:GetStoredConfigData{ optionalKey = "Arm" }.configData
self:SetVar("config", all.spawner_name .. "," .. all.Leg .. "," .. leg.Leg .. "," .. tostring(leg.spawner_name) .. "," .. tostring(next(none)) .. "," .. tostring(all.Arm) .. "," .. tostring(arm.Arm))
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"config"), u"Dirt,3,3,nil,nil,nil,nil");
}

// An object's stored config starts as the config it is created with; later vars don't change it
TEST_F(LuaMessageTests, StoredConfigIsTheCreationConfig) {
	EntityInfo info{};
	info.lot = 4321;
	info.settings.Insert<std::u16string>(u"spawner_name", u"Clouds");
	Entity entity(1152921504606847083, info);
	entity.SetVar<std::u16string>(u"spawner_name", u"changed");
	ASSERT_TRUE(entity.GetStoredConfig().values.contains(u"spawner_name"));
	EXPECT_EQ(entity.GetStoredConfig().values.at(u"spawner_name")->GetValueAsString(), "Clouds");
	EXPECT_EQ(entity.GetVar<std::u16string>(u"spawner_name"), u"changed");
}

// A child gets its parent's ID as parentID, in its stored config and its vars (summoned objects' scripts read it)
TEST_F(LuaMessageTests, ChildConfigHasItsParentID) {
	EntityInfo info{};
	info.lot = 4321;
	Entity child(1152921504606847084, info, nullptr, object.get());
	ASSERT_TRUE(child.GetStoredConfig().values.contains(u"parentID"));
	EXPECT_EQ(child.GetStoredConfig().values.at(u"parentID")->GetValueAsString(), std::to_string(OBJECT));
	EXPECT_EQ(child.GetVar<LWOOBJID>(u"parentID"), OBJECT);
	Entity orphan(1152921504606847085, info);
	EXPECT_FALSE(orphan.GetStoredConfig().values.contains(u"parentID"));
}

// item:UnEquipItem: the item's owner (any object with the item in its inventory) gets UnEquipInventory for it
// within the server
TEST_F(LuaMessageTests, UnEquipItemReachesTheOwner) {
	constexpr LOT HAT = 98100;
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(other->GetLOT()), 0);
	registry.insert_or_assign(static_cast<uint64_t>(HAT), 98100u);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(HAT), 98100u);
	CDItemComponent hat{};
	hat.id = 98100;
	hat.itemType = static_cast<uint32_t>(eItemType::HAT);
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(98100u, hat);
	auto* const inventory = other->AddComponent<InventoryComponent>(-1);
	constexpr LWOOBJID ITEM = 0x1000000000009101LL;
	new Item(ITEM, HAT, inventory->GetInventory(eInventoryType::ITEMS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	ASSERT_NE(inventory->FindItemById(ITEM), nullptr);
	std::vector<LWOOBJID> heard;
	other->RegisterMsg(MessageType::Game::UN_EQUIP_INVENTORY, [&heard](GameMessages::GameMsg& msg) {
		heard.push_back(static_cast<GameMessages::UnEquipInventoryEvent&>(msg).msg.itemToUnequip);
		return true;
	});
	auto* const script = Attach("L_Unequip", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(GAMEOBJ:GetObjectByID(')" + std::to_string(ITEM) + R"('):UnEquipItem{ bImmediate = true })");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(heard, std::vector<LWOOBJID>{ ITEM });
}

// EndCinematic goes to the player's own client, StopNDAudioEmitter to every client; RemoveBuff takes the buff off
// the object and tells every client
TEST_F(LuaMessageTests, EndCinematicStopAudioAndRemoveBuff) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS BuffParameters (BuffID INTEGER, ParameterName TEXT, NumberValue REAL, StringValue TEXT, EffectID INTEGER);");
	auto* const buffs = object->AddComponent<BuffComponent>(-1);
	buffs->ApplyBuff(60, 0.0f, OBJECT);
	ASSERT_TRUE(buffs->HasBuff(60));
	auto* const script = Attach("L_EndCine", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:EndCinematic{ pathName = "TeleCam" }
self:StopNDAudioEmitter{ m_NDAudioEventGUID = "{abc}" }
self:RemoveBuff{ uiBuffID = 60 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(buffs->HasBuff(60));
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::EndCinematic end;
	end.target = PLAYER;
	end.pathName = u"TeleCam";
	EXPECT_PACKET_EQ(StructPacket(end), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::StopNDAudioEmitter stop;
	stop.target = OBJECT;
	stop.NDAudioEventGUID = "{abc}";
	EXPECT_PACKET_EQ(StructPacket(stop), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::RemoveBuff remove;
	remove.target = OBJECT;
	remove.uiBuffID = 60;
	EXPECT_PACKET_EQ(StructPacket(remove), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// GetForwardVector answers from the physics' rotation; HasComponentType from the object's components; TeamGetSize
// from the player's team
TEST_F(LuaMessageTests, ForwardVectorComponentTypeAndTeamSize) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	object->RegisterMsg(&Entity::MsgHasComponentType);
	object->AddComponent<SimplePhysicsComponent>(-1)->SetRotation(QuatUtils::AxisAngle(NiPoint3(0.0f, 1.0f, 0.0f), glm::half_pi<float>()));
	auto* const team = player->AddComponent<TeamsComponent>(-1);
	TeamsComponent::OnTeamUpdate(5, 0, { PLAYER, OTHER, 0x1000000000000099LL });
	auto* const script = Attach("L_Forward", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local forward = self:GetForwardVector().niForwardVector
self:SetVar("forward", string.format("%.2f,%.2f,%.2f", forward.x, forward.y, forward.z))
self:SetVar("has", tostring(self:HasComponentType{ iComponent = 3 }.bHasComponent) .. "," .. tostring(self:HasComponentType{ iComponent = 7 }.bHasComponent))
self:SetVar("team", player:TeamGetSize{}.size .. "," .. player:TeamGetSize{ bOnWorldOnly = true }.size)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"forward"), u"1.00,0.00,0.00");
	EXPECT_EQ(object->GetVar<std::u16string>(u"has"), u"true,false");
	EXPECT_EQ(object->GetVar<std::u16string>(u"team"), GeneralUtils::ASCIIToUTF16("3," + std::to_string(team->GetSize(true))));
}

// CreatePositionString: config text a quick build's rebuild_activators reads back as the same position
TEST_F(LuaMessageTests, CreatePositionStringReadsBackAsThePosition) {
	object->RegisterMsg(&Entity::MsgCreatePositionString);
	auto* const script = Attach("L_PosString", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetVar("pos", self:CreatePositionString{ x = 1.5, y = -2, z = 300.25 }.string))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto text = object->GetVar<std::u16string>(u"pos");
	const auto parts = GeneralUtils::SplitString(GeneralUtils::UTF16ToWTF8(text), 0x1F);
	ASSERT_EQ(parts.size(), 3u);
	const auto pos = GeneralUtils::TryParse<NiPoint3>(parts);
	ASSERT_TRUE(pos.has_value());
	EXPECT_EQ(pos->x, 1.5f);
	EXPECT_EQ(pos->y, -2.0f);
	EXPECT_EQ(pos->z, 300.25f);
}

// onCastSkill hears the skill the object cast
TEST_F(LuaMessageTests, CastSkillReachesTheScript) {
	auto* const script = Attach("L_CastHeard", R"(
function onCastSkill(self, msg) self:SetVar("cast", msg.skillID) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::CastSkill cast;
	cast.target = OBJECT;
	cast.skillID = 1234;
	object->HandleMsg(cast);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"cast"), 1234u);
}

// VehicleGetCurrentLap outside a race: lap 0
TEST_F(LuaMessageTests, VehicleGetCurrentLapOutsideARace) {
	auto* const script = Attach("L_Lap", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetVar("lap", GAMEOBJ:GetObjectByID('1152921504606847072'):VehicleGetCurrentLap{}.uiCurLap))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"lap"), 0u);
}

// StartRailMovement goes to the player's own client with the client's keys (defaults kept for the rest)
TEST_F(LuaMessageTests, StartRailMovementFromAScript) {
	auto* const script = Attach("L_Rail", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:StartRailMovement{ pathName = "Grind_rail_1", pathStart = 2, pathGoForward = false, railActivatorComponentID = 10, railActivatorObjID = self, collisionEnabled = false }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::StartRailMovement rail;
	rail.target = PLAYER;
	rail.pathName = u"Grind_rail_1";
	rail.pathStart = 2;
	rail.goForward = false;
	rail.railActivatorComponentID = 10;
	rail.railActivatorObjectID = OBJECT;
	rail.bCollisionEnabled = false;
	EXPECT_PACKET_EQ(StructPacket(rail), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
}

// onEmoteReceived hears who played which emote at the object
TEST_F(LuaMessageTests, EmoteReceivedReachesTheScript) {
	auto* const script = Attach("L_Emote", R"(
function onEmoteReceived(self, msg) self:SetVar("emote", msg.emoteID .. "," .. msg.senderID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::EmoteReceived emote;
	emote.target = OBJECT;
	emote.senderID = PLAYER;
	emote.emoteID = 356;
	object->HandleMsg(emote);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"emote"), GeneralUtils::ASCIIToUTF16("356," + std::to_string(PLAYER)));
}

// UIMessageServerToSingleClient goes to the player's own client with its { name, value } args
TEST_F(LuaMessageTests, UIMessageServerToSingleClientFromAScript) {
	auto* const script = Attach("L_UIMsg", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:UIMessageServerToSingleClient{ strMessageName = "pushGameState", args = { { "state", "bank" }, { "visible", false }, { "who", self } } }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::UIMessageServerToSingleClient ui;
	ui.target = PLAYER;
	ui.strMessageName = "pushGameState";
	ui.args.Insert("state", std::string("bank"));
	ui.args.Insert("visible", false);
	ui.args.Insert("who", std::to_string(OBJECT));
	EXPECT_PACKET_EQ(StructPacket(ui), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
}

// BouncerTriggered goes to every client
TEST_F(LuaMessageTests, BouncerTriggeredFromAScript) {
	auto* const script = Attach("L_BouncerFired", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(self:BouncerTriggered{ triggerObj = GAMEOBJ:GetObjectByID('1152921504606847072') })");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::BouncerTriggered fired;
	fired.target = OBJECT;
	fired.triggerObj = PLAYER;
	EXPECT_PACKET_EQ(StructPacket(fired), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// PlayerSetCameraCyclingMode goes to the player's own client; the mode by name or number, the default when nil
TEST_F(LuaMessageTests, PlayerSetCameraCyclingModeFromAScript) {
	auto* const script = Attach("L_Cycling", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:PlayerSetCameraCyclingMode{ cyclingMode = ALLOW_CYCLE_TEAMMATES, bAllowCyclingWhileDeadOnly = true }
player:PlayerSetCameraCyclingMode{ cyclingMode = "DISALLOW_CYCLING", bAllowCyclingWhileDeadOnly = false }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 2u);
	GameMessages::PlayerSetCameraCyclingMode cycling;
	cycling.target = PLAYER;
	EXPECT_PACKET_EQ(StructPacket(cycling), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	cycling.cyclingMode = eCyclingMode::DISALLOW_CYCLING;
	cycling.bAllowCyclingWhileDeadOnly = false;
	EXPECT_PACKET_EQ(StructPacket(cycling), PacketTestUtils::FromCapture(sent[1]));
}

// GetCurrentSpeed: the length of the object's velocity; ToggleTrigger turns its trigger off and on
TEST_F(LuaMessageTests, CurrentSpeedAndToggleTrigger) {
	object->RegisterMsg(&Entity::MsgGetCurrentSpeed);
	object->AddComponent<SimplePhysicsComponent>(-1);
	object->SetVelocity(NiPoint3(3.0f, 0.0f, 4.0f));
	auto* const trigger = object->AddComponent<TriggerComponent>(-1, "0:0");
	ASSERT_NE(trigger->GetTrigger(), nullptr);
	trigger->SetTriggerEnabled(true);
	auto* const script = Attach("L_SpeedTrigger", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("speed", self:GetCurrentSpeed{}.fSpeed)
self:ToggleTrigger{ enable = false }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"speed"), 5u);
	EXPECT_FALSE(trigger->GetTrigger()->enabled);
	Call(*script, R"(self:ToggleTrigger{ enable = true })");
	EXPECT_TRUE(trigger->GetTrigger()->enabled);
}

// SetPhysicsVolumeEffect: the phantom's effect, amount and direction, on now
TEST_F(LuaMessageTests, SetPhysicsVolumeEffectFromAScript) {
	// A made volume (as the physics bounds test), so no physics row is read
	object->SetVar<bool>(u"create_physics", true);
	object->SetVar<int32_t>(u"primitiveModelType", 1);
	object->SetVar<float>(u"primitiveModelValueX", 4.0f);
	object->SetVar<float>(u"primitiveModelValueY", 4.0f);
	object->SetVar<float>(u"primitiveModelValueZ", 4.0f);
	auto* const phantom = object->AddComponent<PhantomPhysicsComponent>(-1);
	auto* const script = Attach("L_ForceVolume", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetPhysicsVolumeEffect{ EffectType = 'REPULSE', amount = 50, direction = { x = 0, y = 2, z = 0 }, DistanceBasedEffect = false })");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(phantom->GetEffectType(), ePhysicsEffectType::REPULSE);
	EXPECT_EQ(phantom->GetDirectionalMultiplier(), 50.0f);
	EXPECT_EQ(phantom->GetDirection(), NiPoint3(0.0f, 50.0f, 0.0f)); // the unit direction times the amount, as live sent it
	EXPECT_TRUE(phantom->GetPhysicsEffectActive());
}

// AddThreatRating adds to the combat AI's threat (90 by default); SetPreconditions gives a pet taming preconditions
TEST_F(LuaMessageTests, AddThreatRatingAndPetPreconditions) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
		"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
		"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
		"Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	auto* const combat = object->AddComponent<BaseCombatAIComponent>(-1);
	auto* const pet = other->AddComponent<PetComponent>(-1);
	ASSERT_FALSE(pet->HasPreconditions());
	auto* const script = Attach("L_Threat", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:AddThreatRating{ newThreatObjID = player, ThreatToAdd = 100 }
self:AddThreatRating{ newThreatObjID = player }
GAMEOBJ:GetObjectByID('1152921504606847074'):SetPreconditions{ Preconditions = "358" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(combat->GetThreat(PLAYER), 190.0f);
	EXPECT_TRUE(pet->HasPreconditions());
}

// SetPlayerControlScheme goes to the player's own client (the client's default of no cinematic delay when left
// out); CommandPet reaches the pet within the server
TEST_F(LuaMessageTests, ControlSchemeAndCommandPet) {
	std::string heard;
	object->RegisterMsg(MessageType::Game::COMMAND_PET, [&heard](GameMessages::GameMsg& msg) {
		const auto& command = static_cast<GameMessages::NetGameMsgEvent<GameMessages::CommandPet>&>(msg).msg;
		heard = std::to_string(command.iPetCommandType) + "," + std::to_string(command.ObjIDSource);
		return true;
	});
	auto* const script = Attach("L_Scheme", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:SetPlayerControlScheme{ iScheme = 3, bSwitchCam = true }
self:CommandPet{ iPetCommandType = 6, ObjIDSource = player }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::SetPlayerControlScheme scheme;
	scheme.target = PLAYER;
	scheme.iScheme = static_cast<eControlScheme>(3);
	scheme.bSwitchCam = true;
	scheme.bDelayCamSwitchIfInCinematic = false;
	EXPECT_PACKET_EQ(StructPacket(scheme), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	EXPECT_EQ(heard, "6," + std::to_string(PLAYER));
}

// MessageBoxRespond and ChoiceBoxRespond carry the player that answered as sender; onCinematicUpdate gets the event by
// name
TEST_F(LuaMessageTests, BoxAnswersAndCinematicUpdate) {
	auto* const script = Attach("L_Boxes", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onMessageBoxRespond(self, msg) note(self, "box " .. msg.iButton .. " " .. msg.sender:GetID()) end
function onChoiceBoxRespond(self, msg) note(self, "choice " .. msg.buttonIdentifier .. " " .. msg.sender:GetID()) end
function onCinematicUpdate(self, msg) note(self, "cine " .. msg.event .. " " .. msg.pathName) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond> box;
	box.target = OBJECT;
	box.sender = player.get();
	box.msg.iButton = 1;
	object->HandleMsg(box);
	GameMessages::NetGameMsgEvent<GameMessages::ChoiceBoxRespond> choice;
	choice.target = OBJECT;
	choice.sender = player.get();
	choice.sysAddr = ClientAddress(); // a choice box only takes a client's answer
	choice.msg.buttonIdentifier = u"zone_1100";
	object->HandleMsg(choice);
	GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate> cine;
	cine.target = OBJECT;
	cine.msg.event = eCinematicEvent::ENDED;
	cine.msg.pathName = u"Cam1";
	object->HandleMsg(cine);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto id = std::to_string(PLAYER);
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("box 1 " + id + ";choice zone_1100 " + id + ";cine ENDED Cam1;"));
}

// UnsetProximityRadius and ClearProximityRadius take proximities off; TeamIsOnWorldMember asks the player's team;
// GetGMLevel is 0 for an object that is no player; ModifyFaction adds a faction; RemoveFromAllThreatLists takes the
// object off every combat AI's threats
TEST_F(LuaMessageTests, ProximitiesTeamGMFactionAndThreatLists) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"Factions (faction INTEGER, enemyList TEXT)",
		"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
		"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
		"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	object->RegisterMsg(&Entity::MsgGetGMLevel);
	object->SetProximityRadius(5.0f, "damage", 0);
	object->SetProximityRadius(8.0f, "aggro", 0);
	auto* const proximity = object->GetComponent<ProximityMonitorComponent>();
	ASSERT_NE(proximity, nullptr);
	ASSERT_EQ(proximity->GetProximitiesData().size(), 2u);
	player->AddComponent<TeamsComponent>(-1);
	TeamsComponent::OnTeamUpdate(6, 0, { PLAYER, OTHER });
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	auto* const combat = other->AddComponent<BaseCombatAIComponent>(-1);
	combat->SetThreat(PLAYER, 50.0f);
	auto* const script = Attach("L_Prox", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:UnsetProximityRadius{ name = "damage" }
self:SetVar("afterUnset", 1)
self:SetVar("team", tostring(player:TeamIsOnWorldMember{ i64PlayerID = GAMEOBJ:GetObjectByID('1152921504606847074') }.bResult) .. "," .. tostring(player:TeamIsOnWorldMember{ i64PlayerID = self }.bResult))
local gm = self:GetGMLevel{}
self:SetVar("gm", tostring(gm.bIsGM) .. "," .. gm.ucGMLevel)
self:ModifyFaction{ factionID = 9, bAddFaction = true }
player:RemoveFromAllThreatLists()
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(proximity->GetProximitiesData().size(), 1u);
	EXPECT_TRUE(proximity->GetProximitiesData().contains("aggro"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"team"), GeneralUtils::ASCIIToUTF16(std::string(player->GetComponent<TeamsComponent>()->IsOnWorldMember(OTHER) ? "true" : "false") + ",false"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"gm"), u"false,0");
	EXPECT_EQ(destroyable->GetFactionIDs(), std::vector<int32_t>{ 9 });
	EXPECT_EQ(combat->GetThreat(PLAYER), 0.0f);
	Call(*script, R"(self:ClearProximityRadius{})");
	EXPECT_TRUE(proximity->GetProximitiesData().empty());
}

// RebuildCancel and SetRebuildState reach the quick build within the server; UpdatePlayerStatistic counts for the
// player (as a server's count)
TEST_F(LuaMessageTests, RebuildCancelStateAndPlayerStatistic) {
	std::vector<std::string> heard;
	object->RegisterMsg(MessageType::Game::REBUILD_CANCEL, [&heard](GameMessages::GameMsg& msg) {
		const auto& event = static_cast<GameMessages::NetGameMsgEvent<GameMessages::RebuildCancel>&>(msg);
		heard.push_back("cancel " + std::to_string(event.msg.userID) + (event.msg.bEarlyRelease ? " early" : "") + (event.IsFromClient() ? " client" : ""));
		return true;
	});
	object->RegisterMsg(MessageType::Game::SET_REBUILD_STATE, [&heard](GameMessages::GameMsg& msg) {
		heard.push_back("state " + std::to_string(static_cast<GameMessages::SetRebuildState&>(msg).iState));
		return true;
	});
	auto* const character = player->GetComponent<CharacterComponent>();
	ASSERT_NE(character, nullptr);
	const auto before = character->StatisticsToString();
	auto* const script = Attach("L_RebuildCancel", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:RebuildCancel{ userID = player, bEarlyRelease = true }
self:SetRebuildState{ iState = 2 }
player:UpdatePlayerStatistic{ updateID = 22 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(heard, (std::vector<std::string>{ "cancel " + std::to_string(PLAYER) + " early", "state 2" }));
	EXPECT_NE(character->StatisticsToString(), before);
}

// GetIsOnRail asks the controllable physics; GetCurrentLootMatrix the destroyable; onSetActivityUserData hears a
// user's value being set
TEST_F(LuaMessageTests, OnRailLootMatrixAndActivityUserData) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
	auto* const physics = other->AddComponent<ControllablePhysicsComponent>(-1);
	physics->SetIsOnRail(true);
	object->AddComponent<DestroyableComponent>(-1)->SetLootMatrixID(1234);
	auto* const script = Attach("L_RailLoot", R"(
function onSetActivityUserData(self, msg) self:SetVar("data", msg.typeIndex .. "," .. msg.value .. "," .. msg.userID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("rail", GAMEOBJ:GetObjectByID('1152921504606847074'):GetIsOnRail{}.bIsOnRail)
self:SetVar("matrix", self:GetCurrentLootMatrix{}.iMatrix)
)");
	GameMessages::SetActivityUserData data;
	data.target = OBJECT;
	data.userID = PLAYER;
	data.typeIndex = 2;
	data.value = 7.0f;
	object->HandleMsg(data);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"rail"));
	EXPECT_EQ(object->GetVar<uint64_t>(u"matrix"), 1234u);
	EXPECT_EQ(object->GetVar<std::u16string>(u"data"), GeneralUtils::ASCIIToUTF16("2,7," + std::to_string(PLAYER)));
}

// Help (for the object) goes to the player's own client (rerouted there), LockNodeRotation to every client; SetPhysicsVolumeEffectStatus
// turns the phantom's effect off and on
TEST_F(LuaMessageTests, HelpLockNodeAndVolumeEffectStatus) {
	object->SetVar<bool>(u"create_physics", true);
	object->SetVar<int32_t>(u"primitiveModelType", 1);
	object->SetVar<float>(u"primitiveModelValueX", 4.0f);
	object->SetVar<float>(u"primitiveModelValueY", 4.0f);
	object->SetVar<float>(u"primitiveModelValueZ", 4.0f);
	auto* const phantom = object->AddComponent<PhantomPhysicsComponent>(-1);
	phantom->SetPhysicsEffectActive(true);
	auto* const script = Attach("L_Help", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:Help{ rerouteID = player, iHelpID = 0 }
self:LockNodeRotation{ nodeName = "base" }
self:SetPhysicsVolumeEffectStatus{ bActive = false }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(phantom->GetPhysicsEffectActive());
	ASSERT_GE(sent.size(), 2u);
	GameMessages::Help help;
	help.target = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(help), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::LockNodeRotation lock;
	lock.target = OBJECT;
	lock.nodeName = "base";
	EXPECT_PACKET_EQ(StructPacket(lock), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// GetHolidayEvent: isValid false for an event this server does not run (and for no name)
TEST_F(LuaMessageTests, GetHolidayEventForAnEventNotRunning) {
	auto* const script = Attach("L_Holiday", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("valid", self:GetHolidayEvent{ eventToCheck = "NoSuchEvent" }.isValid)
self:SetVar("empty", self:GetHolidayEvent{}.isValid)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(object->GetVar<bool>(u"valid"));
	EXPECT_FALSE(object->GetVar<bool>(u"empty"));
}

// ConfigureRacingControl hands the { key, value } list to the object's handlers as typed race settings
TEST_F(LuaMessageTests, ConfigureRacingControlSendsTypedSettings) {
	std::u16string path;
	int32_t laps = 0;
	bool sawFloat = false;
	object->RegisterMsg(MessageType::Game::CONFIGURE_RACING_CONTROL, [&](GameMessages::GameMsg& msg) {
		auto& config = static_cast<GameMessages::ConfigureRacingControl&>(msg);
		for (const auto& data : config.racingSettings | std::views::values) {
			if (data->GetKey() == u"Race_PathName" && data->GetValueType() == LDF_TYPE_UTF_16) path = static_cast<const LDFData<std::u16string>*>(data.get())->GetValue();
			if (data->GetKey() == u"Number_of_Laps" && data->GetValueType() == LDF_TYPE_S32) laps = static_cast<const LDFData<int32_t>*>(data.get())->GetValue();
			if (data->GetKey() == u"Scale" && data->GetValueType() == LDF_TYPE_FLOAT) sawFloat = static_cast<const LDFData<float>*>(data.get())->GetValue() == 1.5f;
		}
		return true;
	});
	auto* const script = Attach("L_RaceConfig", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:ConfigureRacingControl{ parameters = { { "Race_PathName", "MainPath" }, { "Number_of_Laps", 3 }, { "Scale", 1.5 } } })");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(path, u"MainPath");
	EXPECT_EQ(laps, 3);
	EXPECT_TRUE(sawFloat);
}

// RotateObject turns the object from where it faces; SetParentObj makes another object its owner, bSetToSelf undoes it
TEST_F(LuaMessageTests, RotateObjectAndSetParentObj) {
	object->AddComponent<SimplePhysicsComponent>(-1);
	object->SetRotation(QuatUtils::IDENTITY);
	auto* const script = Attach("L_RotateParent", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:RotateObject{ rotation = { x = 0, y = math.rad(90), z = 0 } }
self:SetParentObj{ objIDParent = GAMEOBJ:GetObjectByID('1152921504606847074') }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_NEAR(QuatUtils::Euler(object->GetRotation()).y, 1.5708f, 1e-3f);
	EXPECT_EQ(object->GetOwner(), other.get());
	Call(*script, "self:SetParentObj{ bSetToSelf = true }");
	EXPECT_EQ(object->GetOwner(), object.get());
}

// SetParentObj{ bSetToSelf } takes a spawned child away from its parent: GetParentObj then answers with nothing
TEST_F(LuaMessageTests, SetParentObjToSelfLeavesTheParent) {
	EntityInfo childInfo{};
	childInfo.lot = 4321;
	Entity child(1152921504606847081, childInfo, nullptr, other.get());
	other->AddChild(&child);
	Game::entityManager->_addEntity(&child);
	child.RegisterMsg(&Entity::MsgGetParentObj);
	auto* const script = Attach("L_Decouple", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const std::string get = "GAMEOBJ:GetObjectByID('" + std::to_string(child.GetObjectID()) + "')";
	Call(*script, "self:SetVar('before', 'p ' .. " + get + ":GetParentObj().objIDParent:GetID())");
	Call(*script, get + ":SetParentObj{ bSetToSelf = true }");
	Call(*script, "self:SetVar('after', " + get + ":GetParentObj().objIDParent:GetID() == '0')");
	Game::entityManager->_removeEntity(child.GetObjectID());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"before"), GeneralUtils::ASCIIToUTF16("p " + std::to_string(OTHER)));
	EXPECT_TRUE(object->GetVar<bool>(u"after"));
	EXPECT_EQ(child.GetParentEntity(), nullptr);
}

// ShootingGalleryFire from a script reaches the target's handlers as a server message
TEST_F(LuaMessageTests, ShootingGalleryFireFromAScript) {
	bool fromServer = false;
	NiPoint3 target{};
	other->RegisterMsg(MessageType::Game::SHOOTING_GALLERY_FIRE, [&](GameMessages::GameMsg& msg) {
		auto& event = static_cast<GameMessages::ShootingGalleryFireEvent&>(msg);
		fromServer = !event.IsFromClient();
		target = event.msg.targetPos;
		return true;
	});
	auto* const script = Attach("L_SgFire", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(GAMEOBJ:GetObjectByID('1152921504606847074'):ShootingGalleryFire{ targetPos = { x = 1, y = 2, z = 3 } })");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(fromServer);
	EXPECT_EQ(target, NiPoint3(1, 2, 3));
}

// onObjectActivated and onObjectDeactivated hear who turned the switch on and off
TEST_F(LuaMessageTests, ObjectActivatedAndDeactivatedReachTheScript) {
	auto* const script = Attach("L_SwitchHook", R"(
function onObjectActivated(self, msg) self:SetVar("on", msg.activatorID:GetID() .. "," .. msg.objectActivatedID:GetID() .. "," .. msg.componentID) end
function onObjectDeactivated(self, msg) self:SetVar("off", "by " .. msg.deactivatorID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ObjectActivated activated;
	activated.target = OBJECT;
	activated.activatorID = PLAYER;
	activated.objectActivatedID = OBJECT;
	activated.componentID = 42;
	object->HandleMsg(activated);
	GameMessages::ObjectDeactivated deactivated;
	deactivated.target = OBJECT;
	deactivated.deactivatorID = OTHER;
	deactivated.objectActivatedID = OBJECT;
	object->HandleMsg(deactivated);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"on"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + "," + std::to_string(OBJECT) + ",42"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"off"), GeneralUtils::ASCIIToUTF16("by " + std::to_string(OTHER)));
}

// onModularBuildExit hears the player, whether they finished and the modules used, from the modular build's hook
TEST_F(LuaMessageTests, ModularBuildExitReachesTheScript) {
	auto* const script = Attach("L_ModularExit", R"(
function onModularBuildExit(self, msg) self:SetVar("exit", msg.playerID:GetID() .. "," .. tostring(msg.bCompleted) .. "," .. #msg.vLOTsUsed .. "," .. msg.vLOTsUsed[2]) end
)");
	ASSERT_NE(script, nullptr);
	script->OnModularBuildExit(object.get(), player.get(), true, { 6416, 6417, 6418 });
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"exit"), GeneralUtils::ASCIIToUTF16(std::to_string(PLAYER) + ",true,3,6417"));
}

// SetAngularVelocity reaches the physics; EmotePlayed and OrientToAngle go to every client, VehicleLockInput to the
// driver's own
TEST_F(LuaMessageTests, AngularVelocityEmoteOrientAndVehicleLock) {
	auto* const physics = object->AddComponent<SimplePhysicsComponent>(-1);
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	other->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
	auto* const script = Attach("L_SpinEmote", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetAngularVelocity{ angVelocity = { x = 0, y = 2, z = 0 }, bIgnoreDirtyFlags = false }
self:EmotePlayed{ emoteID = 356, targetID = player }
player:OrientToAngle{ fAngle = -0.8, bRelativeToCurrent = true }
GAMEOBJ:GetObjectByID('1152921504606847074'):VehicleLockInput{ bLockWheels = true }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(physics->GetAngularVelocity(), NiPoint3(0, 2, 0));
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::EmotePlayed emote;
	emote.target = OBJECT;
	emote.emoteID = 356;
	emote.targetID = PLAYER;
	EXPECT_PACKET_EQ(StructPacket(emote), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::OrientToAngle orient;
	orient.target = PLAYER;
	orient.fAngle = -0.8f;
	orient.bRelativeToCurrent = true;
	EXPECT_PACKET_EQ(StructPacket(orient), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::VehicleLockInput lock;
	lock.target = OTHER;
	lock.bLockWheels = true;
	EXPECT_PACKET_EQ(StructPacket(lock), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, ClientAddress());
}

// Smash from a server script smashes the object on the server (it dies; with a killerID its loot drops for the
// killer, which needs a zone, so none here)
TEST_F(LuaMessageTests, SmashKillsOnTheServer) {
	auto* const script = Attach("L_Smash", "x = 1\n");
	ASSERT_NE(script, nullptr);
	object->AddComponent<DestroyableComponent>(-1);
	bool died = false;
	object->AddDieCallback([&died]() { died = true; });
	Call(*script, "self:Smash{}");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(died);
}

// onNotifyCombatAIStateChange hears the states by their names in capitals; onPlayerRailArrivedNotification hears the
// waypoint and path
TEST_F(LuaMessageTests, CombatStateAndRailArrivedReachTheScript) {
	auto* const script = Attach("L_StateRail", R"(
function onNotifyCombatAIStateChange(self, msg) self:SetVar("state", msg.currentState .. "," .. msg.previousState) end
function onPlayerRailArrivedNotification(self, msg) self:SetVar("rail", msg.pathName .. "," .. msg.waypointNumber) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::NotifyCombatAIStateChange state;
	state.target = OBJECT;
	state.newState = AiState::aggro;
	state.prevState = AiState::idle;
	object->HandleMsg(state);
	GameMessages::NetGameMsgEvent<GameMessages::PlayerRailArrivedNotification> rail;
	rail.target = OBJECT;
	rail.msg.pathName = u"IceRail";
	rail.msg.waypointNumber = 4;
	ScriptComponent::Forward(*object, rail);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"state"), u"AGGRO,IDLE");
	EXPECT_EQ(object->GetVar<std::u16string>(u"rail"), u"IceRail,4");
}

// RollCurrency rolls the CurrencyTable row; GetLocationsVisited lists the maps; ModifyImagination stays in range;
// DropCurrency without an owner drops nothing
TEST_F(LuaMessageTests, CurrencyLocationsAndImagination) {
	auto& currency = CDClientManager::GetEntriesMutable<CDCurrencyTableTable>();
	currency.push_back(CDCurrencyTable{ .currencyIndex = 132, .npcminlevel = 1, .minvalue = 7, .maxvalue = 7, .id = 0 });
	auto* const characterComponent = player->GetComponent<CharacterComponent>();
	characterComponent->AddVisitedLevel(LWOZONEID(1900, 0, 0));
	characterComponent->AddVisitedLevel(LWOZONEID(1100, 0, 0));
	auto* const destroyable = player->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxImagination(10.0f);
	destroyable->SetImagination(4);
	auto* const script = Attach("L_CoinsVisits", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetVar("coins", self:RollCurrency{ iTable = 132, iLevel = 1 }.iCurrency)
self:SetVar("none", self:RollCurrency{ iTable = 999, iLevel = 1 }.iCurrency)
local maps = player:GetLocationsVisited().locations
self:SetVar("maps", "maps " .. table.concat(maps, ","))
player:ModifyImagination{ amount = 20 }
self:SetVar("high", player:GetImagination().imagination)
player:ModifyImagination{ amount = -30 }
self:DropCurrency{ iAmount = 5 }
)");
	});
	currency.pop_back();
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"coins"), 7u);
	EXPECT_EQ(object->GetVar<uint64_t>(u"none"), 0u);
	EXPECT_EQ(object->GetVar<std::u16string>(u"maps"), u"maps 1100,1900");
	EXPECT_EQ(object->GetVar<uint64_t>(u"high"), 10u);
	EXPECT_EQ(destroyable->GetImagination(), 0);
	EXPECT_TRUE(SentGameMessages<GameMessages::DropClientLoot>(sent).empty());
}

// GetCollisionGroup answers with the physics' group; GetParallelPosition moves the offset into the reference's frame;
// ChatMessageForZone with no behavior models does nothing
TEST_F(LuaMessageTests, CollisionGroupParallelPositionAndZoneChat) {
	other->AddComponent<SimplePhysicsComponent>(-1)->SetCollisionGroup(12);
	object->AddComponent<SimplePhysicsComponent>(-1);
	object->SetPosition(NiPoint3(10, 0, 10));
	object->SetRotation(QuatUtils::FromEuler(NiPoint3(0, 1.5707963f, 0)));
	auto* const script = Attach("L_GroupParallel", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("group", GAMEOBJ:GetObjectByID('1152921504606847074'):GetCollisionGroup().colGroup)
local pos = self:GetParallelPosition{ referenceObject = self, offset = { x = 0, y = 1, z = 2 } }.newPosition
self:SetVar("pos", string.format("pos %.2f,%.2f,%.2f", pos.x, pos.y, pos.z))
self:ChatMessageForZone{ strMessage = "s3kratK1ttN", senderID = 0 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<uint64_t>(u"group"), 12u);
	const auto forward = QuatUtils::Forward(object->GetRotation());
	char expected[64];
	std::snprintf(expected, sizeof(expected), "pos %.2f,%.2f,%.2f", 10 + forward.x * 2, 1 + forward.y * 2, 10 + forward.z * 2);
	EXPECT_EQ(object->GetVar<std::u16string>(u"pos"), GeneralUtils::ASCIIToUTF16(expected));
}

// onRebuildCancel hears the builder letting go, from the quick build once it has checked the cancel
TEST_F(LuaMessageTests, RebuildCancelReachesTheScript) {
	auto* const script = Attach("L_QbCancel", R"(
function onRebuildCancel(self, msg) self:SetVar("cancel", "by " .. msg.userID:GetID() .. "," .. tostring(msg.bEarlyRelease)) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::NetGameMsgEvent<GameMessages::RebuildCancel> cancel;
	cancel.target = OBJECT;
	cancel.msg.userID = PLAYER;
	cancel.msg.bEarlyRelease = true;
	ScriptComponent::Forward(*object, cancel);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"cancel"), GeneralUtils::ASCIIToUTF16("by " + std::to_string(PLAYER) + ",true"));
}

// IsObjectSmashable answers from the destroyable; ClearInventory{ which = "brick" } empties the bricks
TEST_F(LuaMessageTests, IsObjectSmashableAndClearInventory) {
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->SetIsSmashable(true);
	constexpr LOT BRICK = 98200;
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(other->GetLOT()), 0);
	registry.insert_or_assign(static_cast<uint64_t>(BRICK), 98200u);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(BRICK), 98200u);
	CDItemComponent brick{};
	brick.id = 98200;
	brick.itemType = static_cast<uint32_t>(eItemType::BRICK);
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(98200u, brick);
	auto* const inventory = other->AddComponent<InventoryComponent>(-1);
	constexpr LWOOBJID ITEM = 0x1000000000009201LL;
	new Item(ITEM, BRICK, inventory->GetInventory(eInventoryType::BRICKS), 0, 5, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	ASSERT_NE(inventory->FindItemById(ITEM), nullptr);
	auto* const script = Attach("L_SmashableClear", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local answer = self:IsObjectSmashable()
self:SetVar("smashable", answer.smashable)
GAMEOBJ:GetObjectByID('1152921504606847074'):ClearInventory{ which = "brick" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"smashable"));
	EXPECT_EQ(inventory->FindItemById(ITEM), nullptr);
}

// The property zone hooks: edit begin and end from their C++ hooks, model picked up and removed with the player
TEST_F(LuaMessageTests, PropertyEditAndModelHooksReachTheScript) {
	auto* const script = Attach("L_PropertyHooks", R"(
local function note(self, text) self:SetVar("heard", (self:GetVar("heard") or "") .. text .. ";") end
function onZonePropertyEditBegin(self, msg) note(self, "begin") end
function onZonePropertyEditEnd(self, msg) note(self, "end") end
function onZonePropertyModelPickedUp(self, msg) note(self, "up " .. msg.playerID:GetID()) end
function onZonePropertyModelRemoved(self, msg) note(self, "removed " .. msg.playerID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	script->OnZonePropertyEditBegin(object.get());
	object->OnZonePropertyModelPickedUp(player.get());
	object->OnZonePropertyModelRemoved(player.get());
	script->OnZonePropertyEditEnd(object.get());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const std::string p = std::to_string(PLAYER);
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("begin;up " + p + ";removed " + p + ";end;"));
}

// GetPossessedObject answers with what the player rides; PossessObject on what they already ride changes nothing
TEST_F(LuaMessageTests, GetPossessedObjectAndPossessObject) {
	auto* const possessor = player->AddComponent<PossessorComponent>(-1);
	auto* const script = Attach("L_Possess", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(self:SetVar("none", GAMEOBJ:GetObjectByID('1152921504606847072'):GetPossessedObject().possessedObject:GetID() == "0"))");
	possessor->SetPossessable(OTHER);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:SetVar("rides", "r " .. player:GetPossessedObject().possessedObject:GetID())
player:PossessObject{ objToPossess = GAMEOBJ:GetObjectByID('1152921504606847074') }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(object->GetVar<bool>(u"none"));
	EXPECT_EQ(object->GetVar<std::u16string>(u"rides"), GeneralUtils::ASCIIToUTF16("r " + std::to_string(OTHER)));
	EXPECT_EQ(possessor->GetPossessable(), OTHER);
}

// SetParentObj{ objIDParent } re-parents the object: GetParentObj answers with the new parent, which hears ChildLoaded
TEST_F(LuaMessageTests, SetParentObjReparentsAndTellsTheNewParent) {
	EntityInfo childInfo{};
	childInfo.lot = 4321;
	Entity child(1152921504606847082, childInfo, nullptr, object.get());
	object->AddChild(&child);
	Game::entityManager->_addEntity(&child);
	child.RegisterMsg(&Entity::MsgGetParentObj);
	auto* const script = Attach("L_Reparent", R"(
function onChildDetached(self, msg) self:SetVar("detached", "c " .. msg.childID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	LWOOBJID loadedID = LWOOBJID_EMPTY;
	LOT loadedLot = LOT_NULL;
	other->RegisterMsg(MessageType::Game::CHILD_LOADED, [&](GameMessages::GameMsg& msg) {
		auto& loaded = static_cast<GameMessages::ChildLoaded&>(msg);
		loadedID = loaded.childID;
		loadedLot = loaded.templateID;
		return true;
	});
	const std::string get = "GAMEOBJ:GetObjectByID('1152921504606847082')";
	Call(*script, get + ":SetParentObj{ objIDParent = GAMEOBJ:GetObjectByID('1152921504606847074') }");
	Call(*script, "self:SetVar('parent', 'p ' .. " + get + ":GetParentObj().objIDParent:GetID())");
	Game::entityManager->_removeEntity(child.GetObjectID());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(child.GetParentEntity(), other.get());
	EXPECT_EQ(object->GetVar<std::u16string>(u"parent"), GeneralUtils::ASCIIToUTF16("p " + std::to_string(OTHER)));
	EXPECT_EQ(loadedID, 1152921504606847082);
	EXPECT_EQ(loadedLot, 4321);
	// The old parent heard ChildDetached
	EXPECT_EQ(object->GetVar<std::u16string>(u"detached"), u"c 1152921504606847082");
	EXPECT_EQ(other->GetOwner(), other.get());
	EXPECT_EQ(child.GetOwner(), other.get());
}

// CompleteActivity{ userID }: that user's completion events in order (onDoCompleteActivityEvents with the user's
// values, the rating, the saved leaderboard, onActivityLeaderboardUpdated); with no userID, every user's
TEST_F(LuaMessageTests, CompleteActivityRunsEachUsersCompletionEvents) {
	object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_CompleteActivity", R"(
events = ""
local function who(id) if id:GetID() == GAMEOBJ:GetObjectByID('1152921504606847072'):GetID() then return "p" end return "o" end
function onDoCompleteActivityEvents(self, msg) events = events .. "E" .. who(msg.userID) .. msg.fValue1 .. msg.fValue3 .. " " end
function onDoCalculateActivityRating(self, msg) events = events .. "R" .. who(msg.userID) .. " " end
function onActivityLeaderboardUpdated(self, msg) events = events .. "U" .. who(msg.userID) .. " " end
)");
	ASSERT_NE(script, nullptr);
	auto& saved = static_cast<TestSQLDatabase*>(Database::Get())->m_SavedScores;
	saved.clear();
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
self:AddActivityUser{ userID = player }
self:AddActivityUser{ userID = other }
self:SetActivityUserData{ userID = player, typeIndex = 0, value = 7 }
self:SetActivityUserData{ userID = player, typeIndex = 2, value = 2 }
self:SetActivityUserData{ userID = other, typeIndex = 0, value = 4 }
self:CompleteActivity{ userID = player }
self:SetVar("one", "l " .. events)
events = ""
self:CompleteActivity()
self:SetVar("all", "l " .. events)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"one"), u"l Ep72 Rp Up ");
	EXPECT_EQ(object->GetVar<std::u16string>(u"all"), u"l Ep72 Rp Up Eo40 Ro Uo ");
	ASSERT_EQ(saved.size(), 3u);
	EXPECT_EQ(saved[0].player, PLAYER);
	EXPECT_FLOAT_EQ(saved[0].score.primaryScore, 7.0f);
	EXPECT_EQ(saved[2].player, OTHER);
	EXPECT_FLOAT_EQ(saved[2].score.primaryScore, 4.0f);
}

// DoCompleteActivityEvents and ActivityLeaderboardUpdated reach the script with their keys
TEST_F(LuaMessageTests, CompletionEventsCarryTheirKeys) {
	auto* const script = Attach("L_CompletionKeys", R"(
function onDoCompleteActivityEvents(self, msg) self:SetVar("events", "v " .. msg.fValue1 .. " " .. msg.fValue2 .. " " .. msg.fValue3 .. " " .. msg.fValue4 .. " " .. msg.fValue5 .. " " .. msg.userID:GetID()) end
function onActivityLeaderboardUpdated(self, msg) self:SetVar("updated", "u " .. msg.userID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::DoCompleteActivityEvents events;
	events.target = OBJECT;
	events.userID = PLAYER;
	events.fValue1 = 1;
	events.fValue2 = 2;
	events.fValue3 = 3;
	events.fValue4 = 4;
	events.fValue5 = 5;
	object->HandleMsg(events);
	GameMessages::ActivityLeaderboardUpdated updated;
	updated.target = OBJECT;
	updated.userID = OTHER;
	object->HandleMsg(updated);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"events"), GeneralUtils::ASCIIToUTF16("v 1 2 3 4 5 " + std::to_string(PLAYER)));
	EXPECT_EQ(object->GetVar<std::u16string>(u"updated"), GeneralUtils::ASCIIToUTF16("u " + std::to_string(OTHER)));
}

// One CompleteActivity is one play: the script's own UpdateActivityLeaderboard in onDoCompleteActivityEvents (as
// the AG course starter's) and the pass's one save the better score, but timesPlayed goes up once
TEST_F(LuaMessageTests, CompleteActivityCountsOnePlay) {
	object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_CompleteOnePlay", R"(
function onDoCompleteActivityEvents(self, msg)
	self:UpdateActivityLeaderboard{ userID = msg.userID }
	-- a better score before the pass's own save: it is kept, without another play
	self:SetActivityUserData{ userID = msg.userID, typeIndex = 0, value = msg.fValue1 + 1 }
end
)");
	ASSERT_NE(script, nullptr);
	auto* const db = static_cast<TestSQLDatabase*>(Database::Get());
	db->m_SavedScores.clear();
	db->m_UpdatedScores.clear();
	db->m_TimesPlayedIncrements = 0;
	db->m_RememberScores = true;
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
self:AddActivityUser{ userID = player }
self:SetActivityUserData{ userID = player, typeIndex = 0, value = 5 }
self:CompleteActivity{ userID = player }
self:SetActivityUserData{ userID = player, typeIndex = 0, value = 1 }
self:CompleteActivity{ userID = player }
-- outside a pass every save is a play
self:UpdateActivityLeaderboard{ userID = player }
)");
	db->m_RememberScores = false;
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	// Run 1: the first save is a new row (one play), the pass's better 6 replaces it without a play
	ASSERT_EQ(db->m_SavedScores.size(), 1u);
	EXPECT_FLOAT_EQ(db->m_SavedScores[0].score.primaryScore, 5.0f);
	ASSERT_EQ(db->m_UpdatedScores.size(), 1u);
	EXPECT_FLOAT_EQ(db->m_UpdatedScores[0].score.primaryScore, 6.0f);
	EXPECT_FALSE(db->m_UpdatedScores[0].countPlay);
	// Run 2: 1 and then 2 are worse than 6: the script's save counts the play, the pass's does not; the last save
	// outside a pass counts one more
	EXPECT_EQ(db->m_TimesPlayedIncrements, 2u);
}

// DisplayZoneSummary and SetRailMovement go to the player's own client
TEST_F(LuaMessageTests, ZoneSummaryAndRailMovementGoToThePlayer) {
	auto* const script = Attach("L_ZoneSummaryRail", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:DisplayZoneSummary{ sender = self }
player:SetRailMovement{ pathName = "NJ_Rail_01", pathStart = 2, pathGoForward = true, railActivatorObjID = self }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 2u);
	GameMessages::DisplayZoneSummary summary;
	summary.target = PLAYER;
	summary.sender = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(summary), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	GameMessages::SetRailMovement rail;
	rail.target = PLAYER;
	rail.pathName = u"NJ_Rail_01";
	rail.pathStart = 2;
	rail.pathGoForward = true;
	rail.railActivatorObjectID = OBJECT;
	EXPECT_PACKET_EQ(StructPacket(rail), PacketTestUtils::FromCapture(sent[1]));
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
}

// GetNumActivityUsers: how many users the activity has
TEST_F(LuaMessageTests, GetNumActivityUsersCountsTheUsers) {
	object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_NumActivityUsers", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetVar("before", "n " .. self:GetNumActivityUsers().numUsers)
self:AddActivityUser{ userID = GAMEOBJ:GetObjectByID('1152921504606847072') }
self:AddActivityUser{ userID = GAMEOBJ:GetObjectByID('1152921504606847074') }
self:SetVar("after", "n " .. self:GetNumActivityUsers().numUsers)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"before"), u"n 0");
	EXPECT_EQ(object->GetVar<std::u16string>(u"after"), u"n 2");
}

// CompleteMission{ missionID, bShouldGiveRewards }: the player gets the mission (accepted first) and completes it
TEST_F(LuaMessageTests, CompleteMissionCompletesIt) {
	constexpr uint32_t MISSION = 1727;
	CDMissions row{};
	row.id = MISSION;
	row.isMission = true;
	row.cooldownTime = -1;
	row.reward_item1_count = row.reward_item2_count = row.reward_item3_count = row.reward_item4_count = -1;
	row.reward_item1_repeat_count = row.reward_item2_repeat_count = row.reward_item3_repeat_count = row.reward_item4_repeat_count = -1;
	CDClientManager::GetEntriesMutable<CDMissionsTable>().push_back(row);
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Missions (id INTEGER, isMission INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS MissionTasks (id INTEGER, uid INTEGER, taskType INTEGER, target INTEGER, targetGroup TEXT, targetValue INTEGER, taskParam1 TEXT);");
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	auto* const script = Attach("L_CompleteMission", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:CompleteMission{ missionID = 1727, bShouldGiveRewards = false }
player:CompleteMission{ missionID = 0 }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	auto* const mission = missions->GetMission(MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_TRUE(mission->IsComplete());
	CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
}

// The shooting gallery's sends: SetModelToBuild and SpawnModelBricks go to every client,
// NotifyClientShootingGalleryScore with rerouteID to that player's only
TEST_F(LuaMessageTests, ShootingGallerySendsReachTheClients) {
	auto* const script = Attach("L_SgSends", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
local other = GAMEOBJ:GetObjectByID('1152921504606847074')
other:SetModelToBuild{ templateID = 6297 }
other:SpawnModelBricks{ amount = 0.5, pos = { x = 1, y = 2, z = 3 } }
self:NotifyClientShootingGalleryScore{ rerouteID = player, target = other, targetPos = { x = 4, y = 5, z = 6 }, score = 250 }
)");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 3u);
	GameMessages::SetModelToBuild model;
	model.target = OTHER;
	model.modelLot = 6297;
	EXPECT_PACKET_EQ(StructPacket(model), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::SpawnModelBricks bricks;
	bricks.target = OTHER;
	bricks.amount = 0.5f;
	bricks.position = NiPoint3(1, 2, 3);
	EXPECT_PACKET_EQ(StructPacket(bricks), PacketTestUtils::FromCapture(sent[1]));
	GameMessages::NotifyClientShootingGalleryScore score;
	score.target = OBJECT;
	score.targetID = OTHER;
	score.targetPos = NiPoint3(4, 5, 6);
	score.score = 250;
	EXPECT_PACKET_EQ(StructPacket(score), PacketTestUtils::FromCapture(sent[2]));
	EXPECT_EQ(sent[2].sysAddr, ClientAddress());
}

// ActivityNotify reaches the script with its name/value list as a table (shot_done: the projectile's LOT)
TEST_F(LuaMessageTests, ActivityNotifyCarriesItsValues) {
	auto* const script = Attach("L_ActivityNotify", R"(
function onActivityNotify(self, msg) self:SetVar("shot", "s " .. msg.notification["shot_done"]) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ActivityNotify notify;
	notify.target = OBJECT;
	notify.notification.Insert<int32_t>(u"shot_done", 6297);
	object->OnActivityNotify(notify);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"shot"), u"s 6297");
}

// PhysicsComponentReady: simple physics says no phantom, phantom physics says phantom (an object with both hears
// both)
TEST_F(LuaMessageTests, PhysicsComponentReadyReachesTheScript) {
	// A phantom volume looks its LOT up in the registry when it is made
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	auto* const simple = object->AddComponent<SimplePhysicsComponent>(-1);
	auto* const phantom = object->AddComponent<PhantomPhysicsComponent>(-1);
	auto* const script = Attach("L_PhysicsReady", R"(
ready = ""
function onPhysicsComponentReady(self, msg) ready = ready .. tostring(msg.bPhantomPhysics) .. " " end
)");
	ASSERT_NE(script, nullptr);
	simple->OnPhysicsReady();
	phantom->OnPhysicsReady();
	Call(*script, R"(self:SetVar("ready", "r " .. ready))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"ready"), u"r false true ");
}

// RacingPlayerEvent to a car: SMASHED_SOMETHING counts a smashable for the driver; the other types change nothing
// there (power-ups are counted by the smashed object's script, wrecks and finishes by the racing control)
TEST_F(LuaMessageTests, RacingPlayerEventCountsSmashables) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	other->AddComponent<HavokVehiclePhysicsComponent>(-1);
	other->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
	player->GetComponent<CharacterComponent>()->InitializeStatisticsFromString("");
	auto* const script = Attach("L_RaceSmash", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto smashables = [this] {
		const auto split = GeneralUtils::SplitString(player->GetComponent<CharacterComponent>()->StatisticsToString(), ';');
		return split.size() > 24 ? split[24] : std::string();
	};
	const auto before = smashables();
	Call(*script, R"(
local car = GAMEOBJ:GetObjectByID('1152921504606847074')
car:RacingPlayerEvent{ eventType = "POWERUP_IMAGINATION", playerID = car, objectID = self }
car:RacingPlayerEvent{ eventType = "SMASHED_SOMETHING", playerID = car, objectID = self }
car:RacingPlayerEvent{ eventType = "FINISHED_RACE", playerID = car }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(before, "0");
	EXPECT_EQ(smashables(), "1");
}

// The base switch script's path: a script asks a switch for ObjectActivated / ObjectDeactivated with
// SendLuaNotificationRequest and hears them as notifyObjectActivated(self, switch, msg) / notifyObjectDeactivated
TEST_F(LuaMessageTests, SwitchNotificationsReachTheRequester) {
	auto* const script = Attach("L_SwitchNotify", R"(
heard = ""
function notifyObjectActivated(self, button, msg) heard = heard .. "on " .. button:GetID() .. " " .. msg.activatorID:GetID() .. "," end
function notifyObjectDeactivated(self, button, msg) heard = heard .. "off " .. msg.objectActivatedID:GetID() .. "," end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local button = GAMEOBJ:GetObjectByID('1152921504606847074')
self:SendLuaNotificationRequest{ requestTarget = button, messageName = "ObjectActivated" }
self:SendLuaNotificationRequest{ requestTarget = button, messageName = "ObjectDeactivated" }
)");
	EXPECT_EQ(other->GetNotificationRequestCount(), 2u);
	GameMessages::ObjectActivated activated;
	activated.target = OTHER;
	activated.activatorID = PLAYER;
	activated.objectActivatedID = OTHER;
	other->HandleMsg(activated);
	GameMessages::ObjectDeactivated deactivated;
	deactivated.target = OTHER;
	deactivated.deactivatorID = OTHER;
	deactivated.objectActivatedID = OTHER;
	other->HandleMsg(deactivated);
	Call(*script, R"(self:SetVar("heard", "h " .. heard))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), GeneralUtils::ASCIIToUTF16("h on " + std::to_string(OTHER) + " " + std::to_string(PLAYER) + ",off " + std::to_string(OTHER) + ","));
}

// TeamNotifyUpdateMissionTask to a player: every teammate but originalUpdatee hears the update as an
// UpdateMissionTask from the team (the NT combat challenge's dummies)
TEST_F(LuaMessageTests, TeamNotifyUpdateMissionTaskReachesTheTeammates) {
	player->AddComponent<TeamsComponent>(-1);
	TeamsComponent::OnTeamUpdate(7, 0, { PLAYER, OTHER, OBJECT });
	std::vector<std::pair<LWOOBJID, GameMessages::UpdateMissionTask>> heard;
	for (auto* const entity : { player.get(), other.get(), object.get() }) {
		entity->RegisterMsg(MessageType::Game::UPDATE_MISSION_TASK, [&heard, entity](GameMessages::GameMsg& msg) {
			heard.emplace_back(entity->GetObjectID(), static_cast<GameMessages::UpdateMissionTask&>(msg));
			return true;
		});
	}
	auto* const script = Attach("L_TeamNotify", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847072')
player:TeamNotifyUpdateMissionTask{ originalUpdatee = player, taskType = "complete", value = 1339, value2 = 1, target = self }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(heard.size(), 2u);
	EXPECT_EQ(heard[0].first, OTHER);
	EXPECT_EQ(heard[1].first, OBJECT);
	EXPECT_TRUE(heard[0].second.fromTeam);
	EXPECT_EQ(heard[0].second.taskType, u"complete");
	EXPECT_FLOAT_EQ(heard[0].second.value, 1339.0f);
	EXPECT_EQ(heard[0].second.value2, 1);
	EXPECT_EQ(heard[0].second.taskTarget, OBJECT);
}

// SetShootingGalleryParams: the cannon's shooting gallery component takes the settings (the scripts' call)
TEST_F(LuaMessageTests, SetShootingGalleryParamsSetsTheCannon) {
	auto* const gallery = object->AddComponent<ShootingGalleryComponent>(-1);
	auto* const script = Attach("L_SetShootingGalleryParams", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetShootingGalleryParams{ playerPosOffset = {x = 0, y = 0.3, z = -2}, projectileVelocity = 129, cooldown = 800,
	muzzlePosOffset = {x = 0, y = 4.3, z = 9}, minDistance = 30, timeLimit = -1, cameraFOV = 58.6, bUseLeaderboards = false }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto& params = gallery->GetDynamicParams();
	EXPECT_EQ(params.cannonVelocity, 129.0);
	EXPECT_EQ(params.cannonRefireRate, 800.0);
	EXPECT_EQ(params.cannonMinDistance, 30.0);
	EXPECT_EQ(params.cameraBarrelOffset, NiPoint3(0.0f, 4.3f, 9.0f));
	EXPECT_EQ(params.cannonTimeout, -1.0f);
	EXPECT_FLOAT_EQ(params.cannonFOV, 58.6f);
	EXPECT_EQ(gallery->GetPlayerPosOffset(), NiPoint3(0.0f, 0.3f, -2.0f));
	EXPECT_FALSE(gallery->GetUseLeaderboards());
}

// CalculateFiringParameters: the scripts take a shot only when all three of its velocity's axes are not 0
TEST_F(LuaMessageTests, CalculateFiringParametersAnswersTheShot) {
	WorldConfig config;
	config.peGravityValue = 57.0f;
	Game::zoneManager->_setWorldConfig(config);
	object->AddComponent<ShootingGalleryComponent>(-1);
	auto* const script = Attach("L_CalculateFiringParameters", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
self:SetShootingGalleryParams{ projectileVelocity = 129, muzzlePosOffset = {x = 0, y = 4.3, z = 9} }
local near = self:CalculateFiringParameters{ targetPos = {x = 40, y = -3, z = 120}, bUseHighArc = false }
local far = self:CalculateFiringParameters{ targetPos = {x = 100000, y = 0, z = 0}, bUseHighArc = false }
local v = near.outVelVector
self:SetVar("near", tostring(v.x ~= 0 and v.y ~= 0 and v.z ~= 0) .. " " .. near.outSpawnPos.y)
local f = far.outVelVector
self:SetVar("far", f.x .. " " .. f.y .. " " .. f.z)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"near").substr(0, 8), u"true 4.3");
	EXPECT_EQ(object->GetVar<std::u16string>(u"far"), u"0 0 0");
}

// GetActivityReward: the shooting gallery's summary joins its answers into text, so each one is there (0 and empty)
TEST_F(LuaMessageTests, GetActivityRewardAnswersEveryField) {
	object->AddComponent<ScriptedActivityComponent>(-1);
	auto* const script = Attach("L_GetActivityReward", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local r = self:GetActivityReward{ playerID = GAMEOBJ:GetObjectByID('1152921504606847072') }
self:SetVar("reward", r.rewardMoney..","..r.rewardItem1Name..","..r.rewardItem1Image..","..r.rewardItem1StackSize..","..r.rewardItem2Name..","..r.rewardItem2Image..","..r.rewardItem2StackSize)
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"reward"), u"0,,,0,,,0");
}

// DisplayRebuildActivator{ bShow = false }: the quickbuild's activator goes (the robotonist and mech scripts)
TEST_F(LuaMessageTests, DisplayRebuildActivatorHidesIt) {
	// The activator is made through the entity manager, which reads the CDClient: give it an empty one
	if (!CDClientDatabase::isConnected) {
		CDClientDatabase::Connect(":memory:");
		for (const auto* table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	auto* const quickBuild = object->AddComponent<QuickBuildComponent>(-1);
	ASSERT_NE(quickBuild->GetActivator(), nullptr);
	auto* const script = Attach("L_DisplayRebuildActivator", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:DisplayRebuildActivator{ bShow = false }\n");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);
}

// GetEnemyLootTag: the first player to damage the enemy (the ape scripts give it to their anchor quickbuild)
TEST_F(LuaMessageTests, GetEnemyLootTagIsTheFirstPlayerToDamageIt) {
	ASSERT_TRUE(player->IsPlayer());
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(100.0f);
	destroyable->SetHealth(100);
	auto* const script = Attach("L_GetEnemyLootTag", "x = 1\n");
	ASSERT_NE(script, nullptr);
	// No owner yet: the empty object (ID 0, not there), which the ape script's GetID() takes
	Call(*script, R"(self:SetVar("before", "id " .. self:GetEnemyLootTag().enemyID:GetID() .. " " .. tostring(self:GetEnemyLootTag().enemyID:Exists())))");
	destroyable->Damage(1, other->GetObjectID()); // not a player
	destroyable->Damage(1, player->GetObjectID());
	Call(*script, R"(self:SetVar("after", "id " .. self:GetEnemyLootTag().enemyID:GetID()))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"before"), u"id 0 false");
	EXPECT_EQ(object->GetVar<std::u16string>(u"after"), u"id 1152921504606847072");
	EXPECT_EQ(destroyable->GetLootTagOwner(), player->GetObjectID());
}

// RequestActivityStartStop: the cannon scripts pass it on to another object, whose script hears it
TEST_F(LuaMessageTests, RequestActivityStartStopReachesTheScript) {
	auto* const script = Attach("L_RequestActivityStartStop", R"(
function onRequestActivityStartStop(self, msg)
	self:SetVar("heard", tostring(msg.bStart) .. " " .. msg.userID:GetID())
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:RequestActivityStartStop{ bStart = true, userID = GAMEOBJ:GetObjectByID('1152921504606847072') }");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"heard"), u"true 1152921504606847072");
}

// ResetScriptedAIState: the combat AI, home again after leashing, tells its object (o_onevent's onResetScriptedAIState)
TEST_F(LuaMessageTests, ResetScriptedAIStateWhenTheLeashEnds) {
	CDClientDatabase::Connect(":memory:");
	for (const auto* const table : {
		"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
		"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
		"Factions (faction INTEGER, enemyList TEXT)",
		"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
		"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
		"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	// An enemy (faction 4): its leash home runs on the tether timer
	object->AddComponent<DestroyableComponent>(-1)->SetFaction(4);
	auto* const combat = object->AddComponent<BaseCombatAIComponent>(-1);
	auto* const script = Attach("L_ResetScriptedAIState", R"(
function onResetScriptedAIState(self, msg) self:SetVar("reset", "yes") end
)");
	ASSERT_NE(script, nullptr);
	combat->ForceTether();
	ASSERT_TRUE(combat->GetIsTethering());
	combat->Run(1.0f);
	EXPECT_FALSE(combat->GetIsTethering());
	EXPECT_EQ(object->GetVar<std::u16string>(u"reset"), u"yes");
}

// The AG property's zone script hears a model equipped and one removed while equipped, with the player
TEST_F(LuaMessageTests, ZonePropertyModelEquippedAndRemovedWhileEquippedReachTheScript) {
	auto* const script = Attach("L_ZonePropertyModels", R"(
function onZonePropertyModelEquipped(self, msg) self:SetVar("equipped", "p " .. msg.playerID:GetID()) end
function onZonePropertyModelRemovedWhileEquipped(self, msg) self:SetVar("removed", "p " .. msg.playerID:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ZonePropertyModelEquipped equipped;
	equipped.target = object->GetObjectID();
	equipped.playerID = player->GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelEquipped> event(equipped);
	object->HandleMsg(event);
	object->OnZonePropertyModelRemovedWhileEquipped(player.get());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"equipped"), u"p 1152921504606847072");
	EXPECT_EQ(object->GetVar<std::u16string>(u"removed"), u"p 1152921504606847072");
}

// SetShootingGalleryReticuleEffect: the NS gallery's zone script sets its cannon's reticule; every client hears it
TEST_F(LuaMessageTests, SetShootingGalleryReticuleEffectReachesTheClients) {
	auto* const script = Attach("L_SgReticule", "x = 1\n");
	ASSERT_NE(script, nullptr);
	const auto sent = PacketTestUtils::Capture([&] {
		Call(*script, R"(self:SetShootingGalleryReticuleEffect{ inRangeType = "inRange3", cooldownType = "sgCoolDownSmall" })");
	});
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::SetShootingGalleryReticuleEffect effect;
	effect.target = OBJECT;
	effect.inRangeType = u"inRange3";
	effect.cooldownType = u"sgCoolDownSmall";
	EXPECT_PACKET_EQ(StructPacket(effect), PacketTestUtils::FromCapture(sent[0]));
	EXPECT_EQ(sent[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);
}

// An empty object is a proxy, as the client gives one: GetID() "0", Exists() false; text that is no ID gives it too
TEST_F(LuaMessageTests, AnEmptyObjectIsAProxy) {
	auto* const script = Attach("L_EmptyObject", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local none = self:GetParentObj().objIDParent
local junk = GAMEOBJ:GetObjectByID("not an id")
self:SetVar("empty", type(none) .. " " .. none:GetID() .. " " .. tostring(none:Exists()) .. " " .. junk:GetID() .. " " .. tostring(junk:Exists()))
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"empty"), u"userdata 0 false 0 false");
}

// onGetFaction: a script answers for its object (the shooting gallery cannons answer with their user's factions), and
// IsEnemy goes by that answer, as the client's faction checks do
TEST_F(LuaMessageTests, OnGetFactionAnswersForTheObject) {
	auto* const destroyable = object->AddComponent<DestroyableComponent>(-1);
	destroyable->AddFactionNoLookup(7);
	auto* const script = Attach("L_GetFaction", R"(
function onGetFaction(self, msg)
	msg.factionList = { 16 }
	return msg
end
)");
	ASSERT_NE(script, nullptr);
	Entity source(1152921504606847090, info);
	auto* const sourceDestroyable = source.AddComponent<DestroyableComponent>(-1);
	sourceDestroyable->AddFactionNoLookup(6);
	sourceDestroyable->AddEnemyFaction(16);
	EXPECT_TRUE(sourceDestroyable->IsEnemy(object.get()));
	Call(*script, R"(local f = self:GetFaction().factionList; self:SetVar("factions", #f .. " " .. f[1]))");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"factions"), u"1 16");
}

// MatchGetDataForPlayer: the instancer scripts read the player's choices, keep the dropped item for the destination map
// and approve; a script that returns nothing leaves bOK false
TEST_F(LuaMessageTests, MatchGetDataForPlayerIsAnsweredByTheScript) {
	auto* const script = Attach("L_MatchData", R"(
function onMatchGetDataForPlayer(self, msg)
	msg.bOK = false
	if msg.playerChoices.droppedItem == nil or msg.activityID ~= 52 then
		return
	end
	msg.finalValues.droppedItem = msg.playerChoices.droppedItem
	msg.bOK = true
	msg.points = 1
	return msg
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::MatchGetDataForPlayer data;
	data.target = OBJECT;
	data.player = PLAYER;
	data.activityID = 52;
	data.playerChoices.Insert<std::u16string>(u"droppedItem", u"1152921504606847100");
	EXPECT_TRUE(object->HandleMsg(data));
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(data.bOK);
	EXPECT_EQ(data.points, 1);
	ASSERT_TRUE(data.finalValues.values.contains(u"droppedItem"));
	// An ID too big for 32 bits stays text, as SetVar keeps it
	EXPECT_EQ(data.finalValues.values.at(u"droppedItem")->GetValueAsString(), "1152921504606847100");

	GameMessages::MatchGetDataForPlayer other;
	other.target = OBJECT;
	other.activityID = 7;
	other.playerChoices.Insert<std::u16string>(u"droppedItem", u"5");
	EXPECT_TRUE(object->HandleMsg(other));
	EXPECT_FALSE(other.bOK);
	EXPECT_TRUE(other.finalValues.values.empty());
}

// CelebrationCompleted: a script that asked to hear it of the player (the waves zone and NPC scripts do) is told
// when the player's client says the celebration ended
TEST_F(LuaMessageTests, CelebrationCompletedReachesNotificationRequests) {
	auto* const script = Attach("L_Celebration", R"(
function notifyCelebrationCompleted(self, other, msg) self:SetVar("celebrated", other:GetID()) end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:SendLuaNotificationRequest{ requestTarget = GAMEOBJ:GetObjectByID('1152921504606847072'), messageName = \"CelebrationCompleted\" }\n");
	GameMessages::CelebrationCompleted message;
	message.target = PLAYER;
	GameMessages::CelebrationCompletedEvent event(message);
	event.sysAddr = ClientAddress();
	event.sender = player.get();
	EXPECT_TRUE(player->HandleMsg(event));
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::string>(u"celebrated"), "1152921504606847072");
}

// CheckPlayerAssemblyForUniqueModuleByLOT: the NS modular build asks whether the rocket just built (its subkey) has
// one of its parts; the answer comes back to the script as ModuleAssemblyDBDataToLua. Without a subkey every rocket
// of the template is looked at.
TEST_F(LuaMessageTests, ModuleAssemblyCheckAnswersTheCallbackTarget) {
	constexpr LOT ROCKET = 6416;
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(other->GetLOT()), 0);
	registry.insert_or_assign(static_cast<uint64_t>(ROCKET), 98300u);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(ROCKET), 98300u);
	CDItemComponent rocket{};
	rocket.id = 98300;
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(98300u, rocket);
	// The player is the object without a character save here (its inventory loads none)
	auto* const inventory = other->AddComponent<InventoryComponent>(-1);
	auto* const models = inventory->GetInventory(eInventoryType::MODELS);
	LwoNameValue built;
	built.Insert<std::u16string>(u"assemblyPartLOTs", u"1:9515+1:9517+1:9519");
	new Item(0x1000000000009301LL, ROCKET, models, 0, 1, false, built, LWOOBJID_EMPTY, 1152921504606900001LL, eLootSourceType::NONE);
	LwoNameValue older;
	older.Insert<std::u16string>(u"assemblyPartLOTs", u"1:9516+1:9520");
	new Item(0x1000000000009302LL, ROCKET, models, 1, 1, false, older, LWOOBJID_EMPTY, 1152921504606900002LL, eLootSourceType::NONE);
	auto* const script = Attach("L_ModularCheck", R"(
function onModuleAssemblyDBDataToLua(self, msg)
	self:SetVar("answers", (self:GetVar("answers") or "") .. tostring(msg.bDataReady) .. tostring(msg.bAssemblyFound) .. tostring(msg.bModuleFound) .. tostring(msg.playerID:GetID() == '1152921504606847074') .. ";")
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local player = GAMEOBJ:GetObjectByID('1152921504606847074')
local function check(lot, template, subkey)
	player:CheckPlayerAssemblyForUniqueModuleByLOT{ iObjTemplate = lot, iAssemblyTemplate = template, i64modelSubkey = subkey, callbackTarget = self, playerID = player }
end
check(9517, 6416, "1152921504606900001")
check(9516, 6416, "1152921504606900001")
check(9516, 6416, "")
check(9517, 6416, "1152921504606900009")
check(9517, 6417, "")
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"answers"),
		u"truetruetruetrue;truetruefalsetrue;truetruetruetrue;truefalsefalsetrue;truefalsefalsetrue;");
}

// ActivatePhysics: a script switches its phantom volume off and on
TEST_F(LuaMessageTests, ActivatePhysicsSwitchesThePhantom) {
	object->SetVar<bool>(u"create_physics", true);
	object->SetVar<int32_t>(u"primitiveModelType", 1);
	object->SetVar<float>(u"primitiveModelValueX", 4.0f);
	object->SetVar<float>(u"primitiveModelValueY", 4.0f);
	object->SetVar<float>(u"primitiveModelValueZ", 4.0f);
	auto* const phantom = object->AddComponent<PhantomPhysicsComponent>(-1);
	phantom->LoadConfigData();
	ASSERT_NE(phantom->GetdpEntity(), nullptr);
	dpWorld::AddEntity(phantom->GetdpEntity());
	auto* const script = Attach("L_ActivatePhysics", "x = 1\n");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:ActivatePhysics{ bActive = false }\n");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_FALSE(phantom->GetPhysicsActive());
	Call(*script, "self:ActivatePhysics{ bActive = true }\n");
	EXPECT_TRUE(phantom->GetPhysicsActive());
	// Left out, it is on
	Call(*script, "self:ActivatePhysics{ bActive = false }\nself:ActivatePhysics{}\n");
	EXPECT_TRUE(phantom->GetPhysicsActive());
}

// obj:Use{ user = ... }: the server makes the user use the object, and its script hears onUse as from a client's use
TEST_F(LuaMessageTests, UseMakesTheUserUseTheObject) {
	auto* const script = Attach("L_ServerUse", R"(
function onUse(self, msg)
	self:SetVar("used", (self:GetVar("used") or "") .. tostring(msg.user:GetID() == '1152921504606847072') .. tostring(msg.targetObject:GetID() == self:GetID()) .. tostring(msg.originalTarget:GetID() == self:GetID()) .. ";")
end
)");
	ASSERT_NE(script, nullptr);
	object->RegisterMsg(&Entity::MsgUse); // as Entity::Initialize registers it
	Call(*script, R"(
self:Use{ user = GAMEOBJ:GetObjectByID('1152921504606847072') }
self:Use{}
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	// The second has no user: nothing is used
	EXPECT_EQ(object->GetVar<std::u16string>(u"used"), u"truetruetrue;");
}

// PlayerLaunchpadInteract: using a launchpad tells the player first (the pad as sender), so a script listening on the
// player (the foot races) hears it even when the pad then doesn't launch (no rocket here)
TEST_F(LuaMessageTests, LaunchpadUseTellsThePlayer) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE RocketLaunchpadControlComponent (id INTEGER, targetZone INTEGER, defaultZoneID INTEGER, targetScene TEXT, altLandingPrecondition TEXT, altLandingSpawnPointName TEXT, gmLevel INTEGER, useLaunchPrecondition INTEGER, launchPrecondition TEXT);");
	object->AddComponent<RocketLaunchpadControlComponent>(-1);
	auto* const script = Attach("L_FootRace", R"(
function notifyPlayerLaunchpadInteract(self, other, msg)
	self:SetVar("pad", tostring(msg.senderID:GetID() == self:GetID()) .. tostring(msg.targetID:GetID() == other:GetID()))
end
)");
	ASSERT_NE(script, nullptr);
	Call(*script, "self:SendLuaNotificationRequest{ requestTarget = GAMEOBJ:GetObjectByID('1152921504606847072'), messageName = \"PlayerLaunchpadInteract\" }\n");
	object->OnUse(player.get());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"pad"), u"truetrue");
}

// CheckWithinBounds: an instancer answers for the item asking (the race car's precondition) with bPassedCheck and its
// own message
TEST_F(LuaMessageTests, CheckWithinBoundsIsAnsweredByTheScript) {
	auto* const script = Attach("L_WithinBounds", R"(
function onCheckWithinBounds(self, msg)
	self:SetVar("asked", msg.requestingObj:GetID())
	msg.bInBounds = msg.point.x < 5
	msg.altMessage = "MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE"
	return msg
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::CheckWithinBounds bounds;
	bounds.target = OBJECT;
	bounds.point = NiPoint3(1.0f, 2.0f, 3.0f);
	bounds.requestingObj = 0x1000000000000062LL;
	bounds.halfExtents = NiPoint3(1.0f, 1.0f, 1.0f);
	EXPECT_TRUE(object->HandleMsg(bounds));
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_TRUE(bounds.bInBounds);
	EXPECT_TRUE(bounds.wasAbleToCheckBounds);
	EXPECT_EQ(bounds.altMessage, u"MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE");
	EXPECT_EQ(object->GetVar<std::string>(u"asked"), "1152921504606847074");
}

// A server script turns music cues on and off at a sound trigger (the NS concert's repeaters and triggers)
TEST_F(LuaMessageTests, MusicCuesReachTheSoundTrigger) {
	auto* const sound = other->AddComponent<SoundTriggerComponent>(-1);
	auto* const script = Attach("L_MusicCue", "");
	ASSERT_NE(script, nullptr);
	Call(*script, R"(
local trigger = GAMEOBJ:GetObjectByID('1152921504606847074')
trigger:ActivateNDAudioMusicCue{ m_NDAudioMusicCueName = "Concert_1" }
trigger:ActivateNDAudioMusicCue{ m_NDAudioMusicCueName = "Concert_2" }
trigger:DeactivateNDAudioMusicCue{ m_NDAudioMusicCueName = "Concert_1" }
)");
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	ASSERT_EQ(sound->GetMusicCues().size(), 1u);
	EXPECT_EQ(sound->GetMusicCues()[0].name, "Concert_2");
}

// An item script on an item object: told of the equip by the faction trigger, it adds a stat trigger, and reads the
// stat event the trigger posts
TEST_F(LuaMessageTests, ItemScriptsHearTheirFactionTriggerAndStatEvents) {
	player->AddComponent<FactionTriggerComponent>(-1)->Startup();
	auto* const trigger = object->AddComponent<FactionTriggerComponent>(-1);
	trigger->Startup();
	object->SetOwnerOverride(PLAYER);
	auto* const script = Attach("L_ItemTrigger", R"(
function onFactionTriggerItemEquipped(self)
	self:AddStatTrigger{ Name = "Low Imagination", Stat = "IMAGINATION", Operator = "LESS", Value = 1 }
	self:SetVar("equipped", "yes")
end
function onFactionTriggerItemUnequipped(self)
	self:SetVar("equipped", "no")
end
function onItemEquipped(self, msg)
	self:SetVar("item", tostring(msg.bIsEquipped) .. "," .. msg.playerID:GetID())
end
function onStatEventTriggered(self, msg)
	self:SetVar("event", msg.Name .. "," .. msg.Stat .. "," .. msg.OldValue .. "," .. msg.StatValue .. "," ..
		msg.TotalValue .. "," .. msg.Parent:GetID() .. "," .. msg.Sender:GetID())
end
)");
	ASSERT_NE(script, nullptr);
	GameMessages::ItemEquipped equipped;
	equipped.target = OBJECT;
	equipped.bIsEquipped = true;
	equipped.playerID = PLAYER;
	object->HandleMsg(equipped);
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	EXPECT_EQ(object->GetVar<std::u16string>(u"equipped"), u"yes");
	EXPECT_EQ(object->GetVar<std::u16string>(u"item"), u"true,1152921504606847072");
	ASSERT_EQ(trigger->GetStatTriggers().size(), 1u);
	EXPECT_EQ(trigger->GetStatTriggers()[0].name, "Low Imagination");
	EXPECT_EQ(trigger->GetStatTriggers()[0].stat, eStatTriggerStat::IMAGINATION);
	EXPECT_EQ(trigger->GetStatTriggers()[0].op, eStatTriggerOperator::LESS);
	EXPECT_EQ(trigger->GetStatTriggers()[0].value, 1);
	EXPECT_FALSE(trigger->GetStatTriggers()[0].isPercent);
	const std::vector<LWOOBJID> children = { OBJECT };
	EXPECT_EQ(player->GetComponent<FactionTriggerComponent>()->GetStatTriggerChildren(), children);

	GameMessages::StatEventTriggered event;
	event.target = OBJECT;
	event.Sender = OBJECT;
	event.Parent = PLAYER;
	event.Name = "Low Imagination";
	event.Stat = eStatTriggerStat::IMAGINATION;
	event.OldValue = 2;
	event.StatValue = 0;
	event.TotalValue = 6;
	object->HandleMsg(event);
	EXPECT_EQ(object->GetVar<std::u16string>(u"event"), u"Low Imagination,IMAGINATION,2,0,6,1152921504606847072,1152921504606847073");

	equipped.bIsEquipped = false;
	object->HandleMsg(equipped);
	EXPECT_EQ(object->GetVar<std::u16string>(u"equipped"), u"no");
}
