// Whole scripts run as Lua: a phantom that teleports the player next to a group's object (the calls of the
// scripts\zone\FV\l_zone_teleport_to_tree.lua server script)
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "SimplePhysicsComponent.h"
#include "Lua/LuaEngine.h"
#include "Lua/LuaScript.h"
#include "../TestTempDir.h"
#include "../PacketTestUtils.h"
#include "../dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	constexpr const char* SCRIPT = "scripts\\zone\\FV\\l_zone_teleport_to_tree.lua";

	// The same calls as the original script, written for this test
	constexpr const char* FIXTURE = R"(
function onCollisionPhantom(self, msg)
	local found = self:GetObjectsInGroup{ group = "switchTree", ignoreSpawners = true }.objects
	local target = found[1]
	if not target then return end
	local at = target:GetPosition().pos
	msg.objectID:Teleport{ pos = { x = at.x + 4, y = at.y - 10, z = at.z + 4 }, bIgnoreY = false }
end
)";

	void WriteFile(const std::filesystem::path& path, const std::string& text) {
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}
}

class LuaZoneScriptTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000070LL;
	static constexpr LWOOBJID PHANTOM = 0x1000000000000071LL;
	static constexpr LWOOBJID SPAWNER = 0x1000000000000072LL;
	static constexpr LWOOBJID TREE = 0x1000000000000073LL;
	TestTempDir dir{ "lua_zone" };
	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> phantom;
	std::unique_ptr<Entity> spawner;
	std::unique_ptr<Entity> tree;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		info.lot = 999;
		phantom = std::make_unique<Entity>(PHANTOM, info);
		phantom->Initialize();
		// a spawner in the group (left out: ignoreSpawners) and the tree
		info.lot = 176;
		spawner = std::make_unique<Entity>(SPAWNER, info);
		spawner->AddToGroup("switchTree");
		info.lot = 999;
		tree = std::make_unique<Entity>(TREE, info);
		tree->AddToGroup("switchTree");
		tree->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 10.0f, 20.0f, 30.0f });
		for (auto* entity : { player.get(), phantom.get(), spawner.get(), tree.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		Lua::Engine::Configure({});
		for (const auto id : { PLAYER, PHANTOM, SPAWNER, TREE }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		player.reset();
		phantom.reset();
		spawner.reset();
		tree.reset();
		character.reset();
		TearDownDependencies();
	}

	void Run(const std::filesystem::path& scriptsDir) {
		Lua::Engine::Settings settings;
		settings.scriptsDir = scriptsDir;
		Lua::Engine::Configure(settings);
		auto* const script = dynamic_cast<LuaScript*>(CppScripts::GetScript(phantom.get(), SCRIPT));
		ASSERT_NE(script, nullptr);
		ASSERT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
		phantom->AddComponent<ScriptComponent>(-1)->SetScript(script);

		const auto sent = PacketTestUtils::Capture([&] {
			GameMessages::CollisionPhantom msg;
			msg.other = player.get();
			phantom->HandleMsg(msg);
		});
		EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
		ASSERT_EQ(sent.size(), 1u);
		EXPECT_FALSE(sent[0].broadcast);
		EXPECT_EQ(sent[0].sysAddr, ClientAddress());
		GameMessages::Teleport expected;
		expected.target = PLAYER;
		expected.pos = NiPoint3(14.0f, 10.0f, 34.0f);
		expected.bIgnoreY = false;
		EXPECT_PACKET_EQ(StructPacket(expected), PacketTestUtils::FromCapture(sent[0]));
	}
};

TEST_F(LuaZoneScriptTests, GroupObjectsAndPosition) {
	GameMessages::GetObjectsInGroup group;
	group.target = PHANTOM;
	group.group = "switchTree";
	EXPECT_TRUE(phantom->HandleMsg(group));
	EXPECT_EQ(group.objects, (std::vector<LWOOBJID>{ SPAWNER, TREE }));
	group.ignoreSpawners = true;
	phantom->HandleMsg(group);
	EXPECT_EQ(group.objects, (std::vector<LWOOBJID>{ TREE }));
}

// A group lists its objects in the order they joined it, not by ID; ignoreSelf leaves out the object asking and
// group names are case-sensitive
TEST_F(LuaZoneScriptTests, GroupJoinOrderIgnoreSelfAndCase) {
	phantom->AddToGroup("switchTree");
	GameMessages::GetObjectsInGroup group;
	group.target = PHANTOM;
	group.group = "switchTree";
	phantom->HandleMsg(group);
	EXPECT_EQ(group.objects, (std::vector<LWOOBJID>{ SPAWNER, TREE, PHANTOM }));
	tree->RemoveFromGroup("switchTree");
	tree->AddToGroup("switchTree");
	phantom->HandleMsg(group);
	EXPECT_EQ(group.objects, (std::vector<LWOOBJID>{ SPAWNER, PHANTOM, TREE }));
	group.ignoreSelf = true;
	phantom->HandleMsg(group);
	EXPECT_EQ(group.objects, (std::vector<LWOOBJID>{ SPAWNER, TREE }));
	group.group = "SwitchTree";
	phantom->HandleMsg(group);
	EXPECT_TRUE(group.objects.empty());
}

// From Lua: ignoreSelf and the objects table in join order
TEST_F(LuaZoneScriptTests, GroupFromLua) {
	phantom->AddToGroup("switchTree");
	WriteFile(dir / "ai/DLU_TEST/L_GROUP.lua", R"(
function onStartup(self)
	local all = self:GetObjectsInGroup{ group = "switchTree" }.objects
	local others = self:GetObjectsInGroup{ group = "switchTree", ignoreSelf = true, ignoreSpawners = true }.objects
	local order = ""
	for _, obj in ipairs(all) do order = order .. obj:GetID() .. "," end
	self:SetVar("order", order)
	self:SetVar("others", #others)
	self:SetVar("other", others[1]:GetID() .. ",")
end
)");
	Lua::Engine::Settings settings;
	settings.scriptsDir = dir.Path();
	Lua::Engine::Configure(settings);
	auto* const script = dynamic_cast<LuaScript*>(CppScripts::GetScript(phantom.get(), "scripts\\ai\\DLU_TEST\\L_GROUP.lua"));
	ASSERT_NE(script, nullptr);
	script->OnStartup(phantom.get());
	EXPECT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	const auto ids = [](std::initializer_list<LWOOBJID> list) {
		std::string text;
		for (const auto id : list) text += std::to_string(id) + ",";
		return GeneralUtils::ASCIIToUTF16(text);
	};
	EXPECT_EQ(phantom->GetVar<std::u16string>(u"order"), ids({ SPAWNER, TREE, PHANTOM }));
	EXPECT_EQ(phantom->GetVar<uint64_t>(u"others"), 1u);
	EXPECT_EQ(phantom->GetVar<std::u16string>(u"other"), ids({ TREE }));
}

TEST_F(LuaZoneScriptTests, PhantomTeleportsThePlayerByTheTree) {
	WriteFile(dir / "zone/FV/L_ZONE_TELEPORT_TO_TREE.lua", FIXTURE);
	Run(dir.Path());
}

// The original script from a client's resources (DLU_TEST_CLIENT_RES: the client's res folder); skipped without one
TEST_F(LuaZoneScriptTests, OriginalScriptFromTheClient) {
	const char* res = std::getenv("DLU_TEST_CLIENT_RES");
	if (!res || !*res) GTEST_SKIP() << "DLU_TEST_CLIENT_RES is not set";
	Run(std::filesystem::path(res) / "scripts");
}
