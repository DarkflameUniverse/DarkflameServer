// The sandboxed Lua state server scripts run in
#include <gtest/gtest.h>

#include <string>

#include "Lua/LuaVM.h"

namespace {
	// Runs a chunk returning one value, as text ("nil", "true", ...), or "error: ..." when the call failed
	std::string Eval(Lua::VM& vm, const std::string& code) {
		std::string error;
		if (!vm.Load(code, "test", error) || !vm.Call(0, 1, error)) return "error: " + error;
		auto* L = vm.State();
		std::string out;
		if (lua_isnil(L, -1)) out = "nil";
		else if (lua_isboolean(L, -1)) out = lua_toboolean(L, -1) ? "true" : "false";
		else if (lua_isstring(L, -1)) out = lua_tostring(L, -1);
		else out = lua_typename(L, lua_type(L, -1));
		lua_pop(L, 1);
		return out;
	}

	bool StartsWith(const std::string& s, const std::string& prefix) { return s.rfind(prefix, 0) == 0; }

	struct LimitsGuard {
		~LimitsGuard() {
			Lua::VM::SetInstructionLimit(10'000'000);
			Lua::VM::SetMemoryLimit(256LL * 1024 * 1024);
		}
	};
}

TEST(LuaVMTests, DangerousLibrariesAreGone) {
	Lua::VM vm("sandbox");
	ASSERT_TRUE(vm.IsValid());
	EXPECT_EQ(Eval(vm, "return io"), "nil");
	EXPECT_EQ(Eval(vm, "return debug"), "nil");
	EXPECT_EQ(Eval(vm, "return package"), "nil");
	EXPECT_EQ(Eval(vm, "return require"), "nil");
	EXPECT_EQ(Eval(vm, "return dofile"), "nil");
	EXPECT_EQ(Eval(vm, "return loadfile"), "nil");
	EXPECT_EQ(Eval(vm, "return os.execute"), "nil");
	EXPECT_EQ(Eval(vm, "return os.remove"), "nil");
	EXPECT_EQ(Eval(vm, "return os.getenv"), "nil");
	EXPECT_EQ(Eval(vm, "return os.exit"), "nil");
	EXPECT_EQ(Eval(vm, "return string.dump"), "nil");
	EXPECT_EQ(Eval(vm, "return getmetatable('')"), "string");
	// what scripts use is there
	EXPECT_EQ(Eval(vm, "return type(os.time())"), "number");
	EXPECT_EQ(Eval(vm, "return type(os.clock())"), "number");
	EXPECT_EQ(Eval(vm, "return type(os.date('*t'))"), "table");
	EXPECT_EQ(Eval(vm, "return type(coroutine.create)"), "function");
	EXPECT_EQ(Eval(vm, "return ('abc'):upper()"), "ABC");
	EXPECT_EQ(Eval(vm, "return math.floor(2.5)"), "2");
	EXPECT_EQ(Eval(vm, "return table.concat({1, 2}, ',')"), "1,2");
	EXPECT_EQ(Eval(vm, "print('hello', 1)"), "nil");
}

TEST(LuaVMTests, BinaryChunksAreRefused) {
	Lua::VM vm("bytecode");
	std::string error;
	EXPECT_FALSE(vm.Load("\x1bLua\x51", "bin", error));
	EXPECT_NE(error.find("binary"), std::string::npos);
	EXPECT_EQ(Eval(vm, "local f, e = loadstring('\\27Lua'); return e"), "binary chunks are not allowed");
	EXPECT_EQ(Eval(vm, "local done = false; local f, e = load(function() if done then return nil end; done = true; return '\\27Lua' end); return e"), "binary chunks are not allowed");
	// text still loads, in pieces too
	EXPECT_EQ(Eval(vm, "return loadstring('return 5')()"), "5");
	EXPECT_EQ(Eval(vm, "local parts = {'return ', '6'}; local i = 0; return load(function() i = i + 1; return parts[i] end)()"), "6");
}

TEST(LuaVMTests, InstructionLimitStopsTheCallAndTheStateLives) {
	LimitsGuard guard;
	Lua::VM::SetInstructionLimit(100'000);
	Lua::VM vm("loop");
	const auto res = Eval(vm, "while true do end");
	EXPECT_TRUE(StartsWith(res, "error: ")) << res;
	EXPECT_NE(res.find("instruction limit"), std::string::npos) << res;

	// a script's own pcall can't swallow the limit
	const auto caught = Eval(vm, "while true do pcall(function() while true do end end) end");
	EXPECT_NE(caught.find("instruction limit"), std::string::npos) << caught;
	const auto returned = Eval(vm, "pcall(function() while true do end end); return 'escaped'");
	EXPECT_NE(returned.find("instruction limit"), std::string::npos) << returned;

	// the next call gets a fresh budget
	EXPECT_EQ(Eval(vm, "local n = 0; for i = 1, 1000 do n = n + 1 end; return n"), "1000");
}

TEST(LuaVMTests, MemoryLimitFailsTheCall) {
	LimitsGuard guard;
	Lua::VM vm("memory");
	ASSERT_TRUE(vm.IsValid());
	Lua::VM::SetMemoryLimit(Lua::VM::GetTotalMemoryUsed() + 512 * 1024);
	const auto res = Eval(vm, "local t = {}; for i = 1, 1000000 do t[i] = tostring(i) .. 'xxxxxxxxxxxxxxxx' end; return #t");
	EXPECT_NE(res.find("not enough memory"), std::string::npos) << res;
	Lua::VM::SetMemoryLimit(256LL * 1024 * 1024);
	lua_gc(vm.State(), LUA_GCCOLLECT, 0);
	EXPECT_EQ(Eval(vm, "return 'fine'"), "fine");
}

TEST(LuaVMTests, ErrorsCarryATraceback) {
	Lua::VM vm("errors");
	const auto res = Eval(vm, "local function inner() error('boom') end\ninner()");
	EXPECT_NE(res.find("test:1: boom"), std::string::npos) << res;
	EXPECT_NE(res.find("stack traceback"), std::string::npos) << res;
	EXPECT_EQ(lua_gettop(vm.State()), 0);
	std::string error;
	EXPECT_FALSE(vm.Load("this is not lua", "syntax", error));
	EXPECT_NE(error.find("syntax:1:"), std::string::npos) << error;
}

TEST(LuaVMTests, StatesShareTheMemoryBudget) {
	const auto before = Lua::VM::GetTotalMemoryUsed();
	{
		Lua::VM a("a");
		Lua::VM b("b");
		EXPECT_EQ(Lua::VM::GetTotalMemoryUsed() - before, a.GetMemoryUsed() + b.GetMemoryUsed());
		EXPECT_EQ(Lua::VM::FromState(a.State()), &a);
	}
	EXPECT_EQ(Lua::VM::GetTotalMemoryUsed(), before);
}
