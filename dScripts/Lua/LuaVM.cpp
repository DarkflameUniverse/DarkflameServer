#include "LuaVM.h"

#include <cstdlib>
#include <stdexcept>

#include "lauxlib.h"
#include "lualib.h"

#include "DluAssert.h"
#include "LuaLog.h"

namespace {
	int64_t g_InstructionLimit = 10'000'000;
	int64_t g_MemoryLimit = 256LL * 1024 * 1024;
	int64_t g_TotalBytes = 0;

	// Instructions between two budget checks
	constexpr int32_t HOOK_INTERVAL = 1000;

	// Registry key of the stashed debug.traceback (scripts get no debug library)
	const char* const TRACEBACK_KEY = "dlu.traceback";

	constexpr const char* INSTRUCTION_LIMIT_ERROR = "instruction limit reached";

	bool IsBinaryChunk(const std::string_view code) {
		return !code.empty() && code[0] == LUA_SIGNATURE[0];
	}

	// Message handler of every protected call: the error with a traceback
	int Traceback(lua_State* L) {
		if (!lua_isstring(L, 1)) return 1; // an error object that is not text is passed through
		lua_getfield(L, LUA_REGISTRYINDEX, TRACEBACK_KEY);
		if (!lua_isfunction(L, -1)) {
			lua_pop(L, 1);
			return 1;
		}
		lua_pushvalue(L, 1);
		lua_pushinteger(L, 2);
		lua_call(L, 2, 1);
		return 1;
	}

	// loadstring(s [, chunkname]): text only
	int SafeLoadString(lua_State* L) {
		size_t len = 0;
		const char* s = luaL_checklstring(L, 1, &len);
		const char* chunkName = luaL_optstring(L, 2, s);
		if (IsBinaryChunk(std::string_view(s, len))) {
			lua_pushnil(L);
			lua_pushliteral(L, "binary chunks are not allowed");
			return 2;
		}
		if (luaL_loadbuffer(L, s, len, chunkName) == 0) return 1;
		lua_pushnil(L);
		lua_insert(L, -2);
		return 2;
	}

	// load(func [, chunkname]): the pieces are joined, then compiled as text only
	int SafeLoad(lua_State* L) {
		luaL_checktype(L, 1, LUA_TFUNCTION);
		const char* chunkName = luaL_optstring(L, 2, "=(load)");
		lua_settop(L, 2);
		luaL_Buffer b;
		luaL_buffinit(L, &b);
		while (true) {
			lua_pushvalue(L, 1);
			lua_call(L, 0, 1);
			if (lua_isnil(L, -1)) {
				lua_pop(L, 1);
				break;
			}
			if (!lua_isstring(L, -1)) return luaL_error(L, "reader function must return a string");
			if (lua_objlen(L, -1) == 0) {
				lua_pop(L, 1);
				break;
			}
			luaL_addvalue(&b);
		}
		luaL_pushresult(&b);
		size_t len = 0;
		const char* s = lua_tolstring(L, -1, &len);
		if (IsBinaryChunk(std::string_view(s, len))) {
			lua_pushnil(L);
			lua_pushliteral(L, "binary chunks are not allowed");
			return 2;
		}
		if (luaL_loadbuffer(L, s, len, chunkName) == 0) return 1;
		lua_pushnil(L);
		lua_insert(L, -2);
		return 2;
	}

	// print: the server log (debug level), with the state's name
	int LogPrint(lua_State* L) {
		const int32_t n = lua_gettop(L);
		std::string line;
		lua_getglobal(L, "tostring");
		for (int32_t i = 1; i <= n; i++) {
			lua_pushvalue(L, -1);
			lua_pushvalue(L, i);
			lua_call(L, 1, 1);
			const char* s = lua_tostring(L, -1);
			if (!s) return luaL_error(L, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
			if (i > 1) line += '\t';
			line += s;
			lua_pop(L, 1);
		}
		const auto* vm = Lua::VM::FromState(L);
		LUA_LOG_DEBUG("[lua %s] %s", vm ? vm->GetName().c_str() : "?", line.c_str());
		return 0;
	}

	// Errors raised outside any protected call (only possible while the state is set up) end up here instead of
	// the default handler, which would exit the process
	int Panic(lua_State* L) {
		const char* msg = lua_tostring(L, -1);
		throw std::runtime_error(msg ? msg : "lua panic");
	}

	void OpenLibrary(lua_State* L, lua_CFunction open, const char* name) {
		lua_pushcfunction(L, open);
		lua_pushstring(L, name);
		lua_call(L, 1, 0);
	}
}

Lua::VM::VM(std::string name) : m_Name(std::move(name)), m_Thread(std::this_thread::get_id()) {
	m_L = lua_newstate(&VM::Alloc, this);
	if (!m_L) {
		LUA_LOG("Lua state for %s could not be made: the memory budget is spent", m_Name.c_str());
		return;
	}
	lua_atpanic(m_L, &Panic);
	try {
		OpenLibraries();
	} catch (const std::exception& e) {
		LUA_LOG("Lua state for %s could not be set up: %s", m_Name.c_str(), e.what());
		lua_close(m_L);
		m_L = nullptr;
	}
}

Lua::VM::~VM() {
	if (!m_L) return;
	AssertThread();
	lua_close(m_L);
	m_L = nullptr;
}

void Lua::VM::OpenLibraries() {
	OpenLibrary(m_L, luaopen_base, ""); // also opens coroutine
	OpenLibrary(m_L, luaopen_table, LUA_TABLIBNAME);
	OpenLibrary(m_L, luaopen_string, LUA_STRLIBNAME);
	OpenLibrary(m_L, luaopen_math, LUA_MATHLIBNAME);
	OpenLibrary(m_L, luaopen_os, LUA_OSLIBNAME);
	OpenLibrary(m_L, luaopen_debug, LUA_DBLIBNAME);

	// debug: only traceback, kept for error messages
	lua_getglobal(m_L, LUA_DBLIBNAME);
	lua_getfield(m_L, -1, "traceback");
	lua_setfield(m_L, LUA_REGISTRYINDEX, TRACEBACK_KEY);
	lua_pop(m_L, 1);
	lua_pushnil(m_L);
	lua_setglobal(m_L, LUA_DBLIBNAME);

	// os: time, clock and date only
	lua_getglobal(m_L, LUA_OSLIBNAME);
	lua_newtable(m_L);
	for (const char* keep : { "time", "clock", "date" }) {
		lua_getfield(m_L, -2, keep);
		lua_setfield(m_L, -2, keep);
	}
	lua_setglobal(m_L, LUA_OSLIBNAME);
	lua_pop(m_L, 1);

	// string: no dump (bytecode), and the string metatable can't be reached
	lua_getglobal(m_L, LUA_STRLIBNAME);
	lua_pushnil(m_L);
	lua_setfield(m_L, -2, "dump");
	lua_pop(m_L, 1);
	lua_pushliteral(m_L, "");
	if (lua_getmetatable(m_L, -1)) {
		lua_pushliteral(m_L, "string");
		lua_setfield(m_L, -2, "__metatable");
		lua_pop(m_L, 1);
	}
	lua_pop(m_L, 1);

	// base: no file access, text-only chunks, print to the log
	for (const char* removed : { "dofile", "loadfile" }) {
		lua_pushnil(m_L);
		lua_setglobal(m_L, removed);
	}
	lua_register(m_L, "loadstring", &SafeLoadString);
	lua_register(m_L, "load", &SafeLoad);
	lua_register(m_L, "print", &LogPrint);
}

void* Lua::VM::Alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
	auto* vm = static_cast<VM*>(ud);
	const auto oldSize = static_cast<int64_t>(ptr ? osize : 0);
	const auto newSize = static_cast<int64_t>(nsize);
	if (newSize == 0) {
		std::free(ptr);
		vm->m_Bytes -= oldSize;
		g_TotalBytes -= oldSize;
		return nullptr;
	}
	// Growing past the world's budget fails (a Lua memory error); shrinking always succeeds, as Lua requires
	if (newSize > oldSize && g_TotalBytes + (newSize - oldSize) > g_MemoryLimit) return nullptr;
	void* block = std::realloc(ptr, nsize);
	if (!block) return nullptr;
	vm->m_Bytes += newSize - oldSize;
	g_TotalBytes += newSize - oldSize;
	return block;
}

void Lua::VM::CountHook(lua_State* L, lua_Debug* ar) {
	auto* vm = FromState(L);
	if (!vm) return;
	vm->m_Instructions += HOOK_INTERVAL;
	if (!vm->m_OverBudget && vm->m_Instructions <= g_InstructionLimit) return;
	if (!vm->m_OverBudget) {
		vm->m_OverBudget = true;
		// from now on fail at every instruction, so a script's own pcall can't swallow the error and go on
		lua_sethook(L, &VM::CountHook, LUA_MASKCOUNT, 1);
	}
	luaL_error(L, INSTRUCTION_LIMIT_ERROR);
}

Lua::VM* Lua::VM::FromState(lua_State* L) {
	if (!L) return nullptr;
	void* ud = nullptr;
	if (lua_getallocf(L, &ud) != &VM::Alloc) return nullptr;
	return static_cast<VM*>(ud);
}

void Lua::VM::AssertThread() const {
	DluAssert(std::this_thread::get_id() == m_Thread);
}

bool Lua::VM::Load(std::string_view code, const std::string& chunkName, std::string& error) {
	AssertThread();
	if (!m_L) {
		error = "no Lua state";
		return false;
	}
	if (IsBinaryChunk(code)) {
		error = chunkName + ": binary chunks are not allowed";
		return false;
	}
	const std::string name = "@" + chunkName;
	if (luaL_loadbuffer(m_L, code.data(), code.size(), name.c_str()) != 0) {
		const char* msg = lua_tostring(m_L, -1);
		error = msg ? msg : "load failed";
		lua_pop(m_L, 1);
		return false;
	}
	return true;
}

bool Lua::VM::Call(int32_t nargs, int32_t nresults, std::string& error) {
	AssertThread();
	if (!m_L) {
		error = "no Lua state";
		return false;
	}
	const int32_t base = lua_gettop(m_L) - nargs;
	lua_pushcfunction(m_L, &Traceback);
	lua_insert(m_L, base);

	m_Instructions = 0;
	m_OverBudget = false;
	lua_sethook(m_L, &VM::CountHook, LUA_MASKCOUNT, HOOK_INTERVAL);
	const int32_t status = lua_pcall(m_L, nargs, nresults, base);
	const bool overBudget = m_OverBudget;
	m_OverBudget = false;

	if (status == 0 && !overBudget) {
		lua_remove(m_L, base);
		return true;
	}

	if (status == 0) {
		error = INSTRUCTION_LIMIT_ERROR;
	} else if (status == LUA_ERRRUN || status == LUA_ERRMEM || status == LUA_ERRERR) {
		const char* msg = lua_tostring(m_L, -1);
		error = msg ? msg : "(error object is not a string)";
		if (status == LUA_ERRMEM) error = "not enough memory (" + error + ")";
	} else {
		// a C++ exception thrown through the protected call
		error = "a C++ exception ended the call";
	}
	if (overBudget && error.find(INSTRUCTION_LIMIT_ERROR) == std::string::npos) error = std::string(INSTRUCTION_LIMIT_ERROR) + ": " + error;
	lua_settop(m_L, base - 1);
	return false;
}

bool Lua::VM::Run(std::string_view code, const std::string& chunkName, std::string& error) {
	return Load(code, chunkName, error) && Call(0, 0, error);
}

void Lua::VM::SetInstructionLimit(int64_t limit) {
	g_InstructionLimit = limit > 0 ? limit : 10'000'000;
}

int64_t Lua::VM::GetInstructionLimit() {
	return g_InstructionLimit;
}

void Lua::VM::SetMemoryLimit(int64_t bytes) {
	g_MemoryLimit = bytes > 0 ? bytes : 256LL * 1024 * 1024;
}

int64_t Lua::VM::GetMemoryLimit() {
	return g_MemoryLimit;
}

int64_t Lua::VM::GetTotalMemoryUsed() {
	return g_TotalBytes;
}
