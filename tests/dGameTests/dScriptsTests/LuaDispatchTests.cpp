// Which script an object runs once the Lua engine is on: C++ ports win, excluded scripts stay empty, scripts with a
// Lua file and no port run as Lua
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <fstream>

#include "CppScripts.h"
#include "Entity.h"
#include "Lua/LuaEngine.h"
#include "Lua/LuaScript.h"
#include "Lua/LuaScriptIndex.h"
#include "../TestTempDir.h"

namespace {
	constexpr const char* PORTED = "scripts\\02_server\\Map\\General\\L_POI_MISSION.lua";
	constexpr const char* EXCLUDED = "scripts\\empty.lua";
	constexpr const char* UNPORTED = "scripts\\ai\\DLU_TEST\\L_Dispatch_Test.lua";

	void WriteFile(const std::filesystem::path& path, const std::string& text) {
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}
}

class LuaDispatchTests : public GameDependenciesTest {
protected:
	TestTempDir dir{ "lua_scripts" };
	std::unique_ptr<Entity> object;

	void SetUp() override {
		SetUpDependencies();
		object = std::make_unique<Entity>(0x1000000000000040LL, info);
		// the game's scripts in mixed case, as the client ships them
		WriteFile(dir / "02_server/Map/General/l_poi_mission.lua", "x = 1\n");
		WriteFile(dir / "EMPTY.lua", "x = 1\n");
		WriteFile(dir / "ai/dlu_test/L_DISPATCH_TEST.lua", "loaded = true\n");
		WriteFile(dir / "ai/dlu_test/L_Broken.lua", "this is not lua\n");
	}

	void TearDown() override {
		Lua::Engine::Configure({});
		object.reset();
		TearDownDependencies();
	}

	void Enable(std::vector<std::string> forced = {}, bool forceAll = false) {
		Lua::Engine::Settings settings;
		settings.scriptsDir = dir.Path();
		settings.forcedScripts = std::move(forced);
		settings.forceAll = forceAll;
		Lua::Engine::Configure(settings);
	}

	bool IsLua(CppScripts::Script* script) { return dynamic_cast<LuaScript*>(script) != nullptr; }
};

TEST_F(LuaDispatchTests, IndexFindsFilesWithoutRegardToCase) {
	Lua::ScriptIndex index;
	index.Build(dir.Path());
	EXPECT_EQ(index.GetSize(), 4u);
	ASSERT_TRUE(index.Find(UNPORTED));
	EXPECT_EQ(index.Find(UNPORTED)->filename(), "L_DISPATCH_TEST.lua");
	EXPECT_TRUE(index.Find("SCRIPTS/AI/DLU_TEST/l_dispatch_test.lua"));
	EXPECT_FALSE(index.Find("scripts\\ai\\DLU_TEST\\L_MISSING.lua"));
	EXPECT_TRUE(index.FindModule("ai/DLU_TEST/L_Dispatch_Test"));
	EXPECT_TRUE(index.FindModule("ai.dlu_test.l_dispatch_test"));
	EXPECT_TRUE(index.FindModule("empty"));
	EXPECT_EQ(Lua::ScriptIndex::Normalize("./Scripts\\A\\B.LUA"), "scripts/a/b.lua");
}

TEST_F(LuaDispatchTests, EngineOffIsTodaysBehaviour) {
	Lua::Engine::Configure({});
	EXPECT_FALSE(Lua::Engine::IsEnabled());
	EXPECT_EQ(CppScripts::GetScript(object.get(), UNPORTED), CppScripts::GetInvalidScript());
	EXPECT_FALSE(IsLua(CppScripts::GetScript(object.get(), PORTED)));
}

TEST_F(LuaDispatchTests, UnportedScriptWithAFileRunsAsLua) {
	Enable();
	auto* const script = CppScripts::GetScript(object.get(), UNPORTED);
	ASSERT_TRUE(IsLua(script));
	auto* const lua = static_cast<LuaScript*>(script);
	EXPECT_FALSE(lua->IsDisabled());
	// one script per file, whatever the spelling
	EXPECT_EQ(CppScripts::GetScript(object.get(), "scripts\\ai\\dlu_test\\L_DISPATCH_TEST.lua"), script);
	// its chunk ran in its state
	auto* const L = lua->GetVM()->State();
	lua_getglobal(L, "loaded");
	EXPECT_TRUE(lua_toboolean(L, -1));
	lua_pop(L, 1);
}

TEST_F(LuaDispatchTests, CppWinsAndExcludedStaysEmpty) {
	Enable();
	auto* const ported = CppScripts::GetScript(object.get(), PORTED);
	EXPECT_FALSE(IsLua(ported));
	EXPECT_NE(ported, CppScripts::GetInvalidScript());
	EXPECT_EQ(CppScripts::GetScript(object.get(), EXCLUDED), CppScripts::GetInvalidScript());
	EXPECT_EQ(CppScripts::GetScript(object.get(), "scripts\\ai\\DLU_TEST\\L_MISSING.lua"), CppScripts::GetInvalidScript());
	EXPECT_EQ(CppScripts::GetScript(object.get(), ""), CppScripts::GetInvalidScript());
}

TEST_F(LuaDispatchTests, ForcedScriptsRunAsLua) {
	Enable({ PORTED });
	EXPECT_TRUE(IsLua(CppScripts::GetScript(object.get(), PORTED)));
	EXPECT_FALSE(IsLua(CppScripts::GetScript(object.get(), EXCLUDED)));

	Enable({}, true);
	EXPECT_TRUE(IsLua(CppScripts::GetScript(object.get(), PORTED)));
	EXPECT_TRUE(IsLua(CppScripts::GetScript(object.get(), EXCLUDED)));
	// forcing needs the file
	EXPECT_EQ(CppScripts::GetScript(object.get(), "scripts\\ai\\DLU_TEST\\L_MISSING.lua"), CppScripts::GetInvalidScript());

	Enable();
	EXPECT_FALSE(IsLua(CppScripts::GetScript(object.get(), PORTED)));
}

TEST_F(LuaDispatchTests, ScriptThatFailsToLoadIsDisabled) {
	Enable();
	auto* const script = dynamic_cast<LuaScript*>(CppScripts::GetScript(object.get(), "scripts\\ai\\DLU_TEST\\L_Broken.lua"));
	ASSERT_NE(script, nullptr);
	EXPECT_TRUE(script->IsDisabled());
	EXPECT_NE(script->GetDisabledReason().find("L_Broken"), std::string::npos) << script->GetDisabledReason();
}
