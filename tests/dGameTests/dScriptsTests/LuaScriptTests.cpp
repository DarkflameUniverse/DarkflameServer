// A game script run as Lua: its state, the self proxy, object vars and onStartup
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <fstream>

#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "LDFFormat.h"
#include "Lua/LuaEngine.h"
#include "Lua/LuaObject.h"
#include "Lua/LuaScript.h"
#include "Lua/LuaVM.h"
#include "../TestTempDir.h"

namespace {
	void WriteFile(const std::filesystem::path& path, const std::string& text) {
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}
}

class LuaScriptTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID FIRST = 0x1000000000000050LL;
	static constexpr LWOOBJID SECOND = 0x1000000000000051LL;
	TestTempDir dir{ "lua_script" };
	std::unique_ptr<Entity> first;
	std::unique_ptr<Entity> second;

	void SetUp() override {
		SetUpDependencies();
		info.lot = 1234;
		first = std::make_unique<Entity>(FIRST, info);
		second = std::make_unique<Entity>(SECOND, info);
		Game::entityManager->_addEntity(first.get());
		Game::entityManager->_addEntity(second.get());
	}

	void TearDown() override {
		Lua::Engine::Configure({});
		Game::entityManager->_removeEntity(FIRST);
		Game::entityManager->_removeEntity(SECOND);
		first.reset();
		second.reset();
		TearDownDependencies();
	}

	// Writes scripts\ai\DLU_TEST\<name>.lua and returns the script the engine runs for it
	LuaScript* Script(const std::string& name, const std::string& code) {
		WriteFile(dir / "ai/DLU_TEST" / (name + ".lua"), code);
		Lua::Engine::Settings settings;
		settings.scriptsDir = dir.Path();
		Lua::Engine::Configure(settings);
		return dynamic_cast<LuaScript*>(CppScripts::GetScript(first.get(), "scripts\\ai\\DLU_TEST\\" + name + ".lua"));
	}

	// Runs code in the script's state with self bound to an object, returning one value as text
	std::string Eval(LuaScript& script, const Entity& self, const std::string& code) {
		auto* const vm = script.GetVM();
		std::string error;
		if (!vm->Load("local self = ...\n" + code, "eval", error)) return "error: " + error;
		Lua::Object::Push(vm->State(), &self);
		if (!vm->Call(1, 1, error)) return "error: " + error;
		const char* s = lua_tostring(vm->State(), -1);
		std::string out = lua_isnil(vm->State(), -1) ? "nil" : lua_isboolean(vm->State(), -1) ? (lua_toboolean(vm->State(), -1) ? "true" : "false") : (s ? s : "?");
		lua_pop(vm->State(), 1);
		return out;
	}
};

TEST_F(LuaScriptTests, OnStartupSetsVarsOfEachType) {
	auto* const script = Script("L_Vars", R"(
function onStartup(self)
	self:SetVar("flag", true)
	self:SetVar("count", 3)
	self:SetVar("negative", -7)
	self:SetVar("half", 0.5)
	self:SetVar("name", "hello")
	self:SetVar("forced", "|123")
	self:SetVar("numericText", "42")
	self:SetVar("big", 5000000000)
	self:SetVar("me", self)
	self:SetVar("list", { 10, 20 })
	self:SetVar("ignored", function() end)
end
)");
	ASSERT_NE(script, nullptr);
	ASSERT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	script->OnStartup(first.get());
	ASSERT_FALSE(script->IsDisabled()) << script->GetDisabledReason();

	auto type = [this](const char16_t* name) {
		const auto& vars = first->GetSettings().values;
		const auto it = vars.find(name);
		return it != vars.end() ? it->second->GetValueType() : LDF_TYPE_UNKNOWN;
	};
	EXPECT_EQ(type(u"flag"), LDF_TYPE_BOOLEAN);
	EXPECT_TRUE(first->GetVar<bool>(u"flag"));
	EXPECT_EQ(type(u"count"), LDF_TYPE_U64);
	EXPECT_EQ(first->GetVar<uint64_t>(u"count"), 3u);
	EXPECT_EQ(static_cast<int64_t>(first->GetVar<uint64_t>(u"negative")), -7);
	EXPECT_EQ(type(u"half"), LDF_TYPE_DOUBLE);
	EXPECT_DOUBLE_EQ(first->GetVar<double>(u"half"), 0.5);
	EXPECT_EQ(type(u"name"), LDF_TYPE_UTF_16);
	EXPECT_EQ(first->GetVar<std::u16string>(u"name"), u"hello");
	EXPECT_EQ(first->GetVar<std::u16string>(u"forced"), u"123");
	EXPECT_EQ(type(u"numericText"), LDF_TYPE_U64);
	EXPECT_EQ(type(u"big"), LDF_TYPE_UTF_8);
	EXPECT_EQ(first->GetVar<std::string>(u"big"), "5000000000");
	EXPECT_EQ(type(u"me"), LDF_TYPE_OBJID);
	EXPECT_EQ(first->GetVar<LWOOBJID>(u"me"), FIRST);
	EXPECT_EQ(first->GetVar<uint64_t>(u"list.1"), 10u);
	EXPECT_EQ(first->GetVar<uint64_t>(u"list.2"), 20u);
	EXPECT_EQ(type(u"ignored"), LDF_TYPE_UNKNOWN);
}

TEST_F(LuaScriptTests, GetVarReadsBackAndDeleteVarRemoves) {
	auto* const script = Script("L_GetVar", "x = 1\n");
	ASSERT_NE(script, nullptr);
	first->SetVar<int32_t>(u"s32", -4);
	first->SetVar<float>(u"f", 1.5f);
	first->SetVar<std::u16string>(u"w", u"text");
	first->SetVar<LWOOBJID>(u"other", SECOND);
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('s32')"), "-4");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('f')"), "1.5");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('w')"), "text");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('missing')"), "nil");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('other'):GetID()"), std::to_string(SECOND));
	EXPECT_EQ(Eval(*script, *first, "self:SetVar('n', 2); return self:GetVar('n') + 1"), "3");
	EXPECT_EQ(Eval(*script, *first, "self:DeleteVar('w'); return self:GetVar('w')"), "nil");
	EXPECT_EQ(Eval(*script, *first, "self:SetVar('f', nil); return self:GetVar('f')"), "nil");
	EXPECT_FALSE(first->HasVar(u"f"));
	// a nested table is an error
	EXPECT_NE(Eval(*script, *first, "self:SetVar('t', { {1} })").find("nested tables"), std::string::npos);
}

TEST_F(LuaScriptTests, ProxyIdentity) {
	auto* const script = Script("L_Proxy", "x = 1\n");
	ASSERT_NE(script, nullptr);
	EXPECT_EQ(Eval(*script, *first, "return self:GetID()"), std::to_string(FIRST));
	EXPECT_EQ(Eval(*script, *first, "return self:Exists()"), "true");
	first->SetVar<LWOOBJID>(u"me", FIRST);
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('me') == self"), "true");
	first->SetVar<LWOOBJID>(u"gone", 0x1000000000000999LL);
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('gone'):Exists()"), "false");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('gone'):GetVar('x')"), "nil");
	// a method the server doesn't have returns nil instead of failing
	EXPECT_EQ(Eval(*script, *first, "return self:SomethingNotYetSupported{ a = 1 }"), "nil");
}

// One state per script file: objects running it share globals, and keep their own state in vars
TEST_F(LuaScriptTests, ObjectsShareGlobalsAndKeepVars) {
	auto* const script = Script("L_Shared", R"(
starts = 0
function onStartup(self)
	starts = starts + 1
	self:SetVar("order", starts)
end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(first.get());
	script->OnStartup(second.get());
	EXPECT_EQ(first->GetVar<uint64_t>(u"order"), 1u);
	EXPECT_EQ(second->GetVar<uint64_t>(u"order"), 2u);
	EXPECT_EQ(Eval(*script, *first, "return starts"), "2");
}

TEST_F(LuaScriptTests, ErrorInOnStartupDisablesTheScript) {
	auto* const script = Script("L_Error", R"(
function onStartup(self)
	self:SetVar("before", true)
	error("broken")
end
)");
	ASSERT_NE(script, nullptr);
	script->OnStartup(first.get());
	EXPECT_TRUE(script->IsDisabled());
	EXPECT_NE(script->GetDisabledReason().find("broken"), std::string::npos) << script->GetDisabledReason();
	EXPECT_NE(script->GetDisabledReason().find("onStartup"), std::string::npos) << script->GetDisabledReason();
	EXPECT_TRUE(first->GetVar<bool>(u"before"));
	// the object lives on; the disabled script is not called again
	script->OnStartup(second.get());
	EXPECT_FALSE(second->HasVar(u"before"));
	EXPECT_EQ(Lua::VM::FromState(script->GetVM()->State()), script->GetVM());
}

TEST_F(LuaScriptTests, RequireLoadsAModuleOncePerState) {
	WriteFile(dir / "o_dlu_lib.lua", "loads = (loads or 0) + 1\nfunction libValue() return 7 end\n");
	WriteFile(dir / "ai/DLU_TEST/L_Lib_Two.lua", "return { value = 9 }\n");
	auto* const script = Script("L_Require", R"(
require('o_dlu_lib')
require('O_DLU_LIB')
local two = require('ai/DLU_TEST/L_Lib_Two')
function onStartup(self)
	self:SetVar("value", libValue() + two.value)
end
)");
	ASSERT_NE(script, nullptr);
	ASSERT_FALSE(script->IsDisabled()) << script->GetDisabledReason();
	script->OnStartup(first.get());
	EXPECT_EQ(first->GetVar<uint64_t>(u"value"), 16u);
	// the same name loads once; another spelling of it is another module, as in the original engine
	EXPECT_EQ(Eval(*script, *first, "require('o_dlu_lib'); return loads"), "2");
	EXPECT_NE(Eval(*script, *first, "require('o_missing')").find("not found"), std::string::npos);
}

// GetVar of a table SetVar flattened gives the table back, one level deep, number-like keys as numbers
TEST_F(LuaScriptTests, GetVarRebuildsAFlattenedTable) {
	auto* const script = Script("L_Table", "x = 1\n");
	ASSERT_NE(script, nullptr);
	EXPECT_EQ(Eval(*script, *first, "self:SetVar('t', { 10, 20, name = 'a', [2.5] = true }); local t = self:GetVar('t'); return t[1] + t[2] .. t.name .. tostring(t[2.5])"), "30atrue");
	EXPECT_EQ(Eval(*script, *first, "return type(self:GetVar('t'))"), "table");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('t')['1']"), "nil");
	// a var of the name itself wins
	EXPECT_EQ(Eval(*script, *first, "self:SetVar('t', 5); return self:GetVar('t')"), "5");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('nothing')"), "nil");
}

// An int64 too big for 32 bits reads back as its text (SetVar keeps one that big as text too)
TEST_F(LuaScriptTests, LargeInt64ReadsAsText) {
	auto* const script = Script("L_Int64", "x = 1\n");
	ASSERT_NE(script, nullptr);
	first->SetVar<uint64_t>(u"huge", 5000000000ULL);
	first->SetVar<uint64_t>(u"edge", 4294967295ULL);
	first->SetVar<uint64_t>(u"neg", static_cast<uint64_t>(-3LL));
	EXPECT_EQ(Eval(*script, *first, "return type(self:GetVar('huge')) .. self:GetVar('huge')"), "string5000000000");
	EXPECT_EQ(Eval(*script, *first, "return type(self:GetVar('edge'))"), "number");
	EXPECT_EQ(Eval(*script, *first, "return self:GetVar('neg')"), "-3");
	// above UINT32_MAX SetVar stores text, below it an int64
	EXPECT_EQ(Eval(*script, *first, "self:SetVar('a', 3000000000); self:SetVar('b', 8589934592); return 1"), "1");
	EXPECT_EQ(first->GetSettings().values.at(u"a")->GetValueType(), LDF_TYPE_U64);
	EXPECT_EQ(first->GetSettings().values.at(u"b")->GetValueType(), LDF_TYPE_UTF_8);
}
