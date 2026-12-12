// The vendored Lua 5.1.5 as DLU builds it: float numbers, compiled as C++
#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

namespace {
	struct LuaState {
		lua_State* L = luaL_newstate();
		LuaState() { luaL_openlibs(L); }
		~LuaState() { lua_close(L); }
	};

	// Runs a chunk and returns its single result as a string (or the error text)
	std::string Eval(lua_State* L, const char* code) {
		if (luaL_loadstring(L, code) != 0 || lua_pcall(L, 0, 1, 0) != 0) {
			std::string err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "?";
			lua_pop(L, 1);
			return "error: " + err;
		}
		std::string out = lua_isnil(L, -1) ? "nil" : (lua_isboolean(L, -1) ? (lua_toboolean(L, -1) ? "true" : "false") : lua_tostring(L, -1));
		lua_pop(L, 1);
		return out;
	}

	int g_Destroyed = 0;
	struct Counted { ~Counted() { ++g_Destroyed; } };

	int ThrowsLuaError(lua_State* L) {
		Counted guard;
		return luaL_error(L, "from C++");
	}

	int ThrowsCppException(lua_State* L) {
		Counted guard;
		throw std::runtime_error("cpp");
	}
}

TEST(LuaLibraryTests, NumbersAreFloats) {
	static_assert(sizeof(lua_Number) == 4, "lua_Number is a float");
	LuaState s;
	EXPECT_EQ(Eval(s.L, "return 2^24 + 1 == 2^24"), "true");
	EXPECT_EQ(Eval(s.L, "return 2^23 + 1 == 2^23"), "false");
	EXPECT_EQ(Eval(s.L, "return tostring(0.5)"), "0.5");
	EXPECT_EQ(Eval(s.L, "return tostring(3)"), "3");
	// a float promoted to double prints its exact value
	EXPECT_EQ(Eval(s.L, "return tostring(0.1)"), "0.10000000149012");
	EXPECT_EQ(Eval(s.L, "return tonumber('16777217')"), "16777216");
}

TEST(LuaLibraryTests, Lua51Semantics) {
	LuaState s;
	EXPECT_EQ(Eval(s.L, "return table.getn({1, 2, 3})"), "3");
	EXPECT_EQ(Eval(s.L, "return select('#', unpack({1, 2}))"), "2");
	EXPECT_EQ(Eval(s.L, "local f = function() return x end; setfenv(f, {x = 7}); return f()"), "7");
	EXPECT_EQ(Eval(s.L, "return 7 % 3"), "1");
	EXPECT_EQ(Eval(s.L, "return string.format('%d', 42)"), "42");
}

TEST(LuaLibraryTests, ErrorsUnwindCppFrames) {
	LuaState s;
	g_Destroyed = 0;
	lua_pushcfunction(s.L, ThrowsLuaError);
	EXPECT_NE(lua_pcall(s.L, 0, 0, 0), 0);
	EXPECT_EQ(std::string(lua_tostring(s.L, -1)), "from C++");
	lua_pop(s.L, 1);
	EXPECT_EQ(g_Destroyed, 1);

	// a C++ exception thrown by a binding is caught by the protected call, and destructors ran
	lua_pushcfunction(s.L, ThrowsCppException);
	EXPECT_NE(lua_pcall(s.L, 0, 0, 0), 0);
	lua_settop(s.L, 0);
	EXPECT_EQ(g_Destroyed, 2);

	// the state still works afterwards
	EXPECT_EQ(Eval(s.L, "return 1 + 1"), "2");
}

TEST(LuaLibraryTests, ReaderNotCalledAfterEnd) {
	LuaState s;
	EXPECT_EQ(Eval(s.L, "local n = 0; load(function() n = n + 1; return nil end); return n"), "1");
}

TEST(LuaLibraryTests, CCallDepthIsCapped) {
	LuaState s;
	// nested C calls (pcall inside pcall) stop at the C-call cap instead of overflowing the C stack
	const auto res = Eval(s.L, "local function f(n) return pcall(f, n + 1) end; local ok = f(0); return 'done'");
	EXPECT_EQ(res, "done");
}
