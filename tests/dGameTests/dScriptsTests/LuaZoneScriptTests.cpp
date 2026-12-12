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
