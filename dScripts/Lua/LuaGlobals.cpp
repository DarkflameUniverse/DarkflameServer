#include "LuaGlobals.h"

#include <string>
#include <vector>

#include "lauxlib.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "LuaObject.h"
#include "LuaScript.h"
#include "dZoneManager.h"

namespace {
	// Methods are called with ':' on GAMEOBJ or the timer object: argument 1 is that object, and is ignored

	// timer:AddTimerWithCancel(time, name, obj): a name already running starts a second timer, both fire
	int AddTimerWithCancel(lua_State* L) {
		const auto time = static_cast<float>(luaL_checknumber(L, 2));
		const char* name = luaL_checkstring(L, 3);
		auto* const entity = Lua::Object::ToEntity(L, 4);
		if (!entity) return 0;
		entity->AddTimer(name, time);
		if (auto* const script = LuaScript::FromState(L)) script->NoteTimer(entity->GetObjectID(), name);
		return 0;
	}

	int CancelTimer(lua_State* L) {
		const char* name = luaL_checkstring(L, 2);
		auto* const entity = Lua::Object::ToEntity(L, 3);
		if (entity) entity->CancelTimer(name);
		return 0;
	}

	int CancelAllTimers(lua_State* L) {
		auto* const entity = Lua::Object::ToEntity(L, 2);
		if (entity) entity->CancelAllTimers();
		return 0;
	}

	// GAMEOBJ:GetTimer()
	int GetTimer(lua_State* L) {
		lua_getfield(L, LUA_REGISTRYINDEX, "dlu.timer");
		return 1;
	}

	// GAMEOBJ:GetObjectByID(id): the object's proxy (an ID as text, as GetID gives it, or a proxy)
	int GetObjectByID(lua_State* L) {
		const auto id = Lua::Object::ToID(L, 2);
		if (!id) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Object::Push(L, *id);
		return 1;
	}

	// GAMEOBJ:GetZoneControlID(): the zone control object, or nil when the zone has none
	int GetZoneControlID(lua_State* L) {
		auto* const zoneControl = Game::entityManager ? Game::entityManager->GetZoneControlEntity() : nullptr;
		if (!zoneControl) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Object::Push(L, zoneControl);
		return 1;
	}

	// GAMEOBJ:DeleteObject(obj): the object leaves the world (nothing for one that is gone)
	int DeleteObject(lua_State* L) {
		auto* const entity = Lua::Object::ToEntity(L, 2);
		if (entity && Game::entityManager) Game::entityManager->DestroyEntity(entity);
		return 0;
	}

	// LEVEL:GetCurrentZoneID(): the zone's map ID (1200 for Nimbus Station)
	int GetCurrentZoneID(lua_State* L) {
		lua_pushnumber(L, Game::zoneManager ? static_cast<lua_Number>(Game::zoneManager->GetZoneID().GetMapID()) : 0);
		return 1;
	}

	// LEVEL:GetSpawnerByName(name): the spawner object of that name (the first by object ID when several share it),
	// or nil
	int GetSpawnerByName(lua_State* L) {
		const char* name = luaL_checkstring(L, 2);
		const auto ids = Game::zoneManager ? Game::zoneManager->GetSpawnerIDsByName(name) : std::vector<LWOOBJID>{};
		if (ids.empty()) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Object::Push(L, ids.front());
		return 1;
	}

	void SetFunctions(lua_State* L, const luaL_Reg* functions) {
		for (; functions->name; ++functions) {
			lua_pushcfunction(L, functions->func);
			lua_setfield(L, -2, functions->name);
		}
	}
}

void Lua::Globals::Register(lua_State* L) {
	const luaL_Reg timer[] = {
		{ "AddTimerWithCancel", &AddTimerWithCancel },
		{ "CancelTimer", &CancelTimer },
		{ "CancelAllTimers", &CancelAllTimers },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, timer);
	lua_setfield(L, LUA_REGISTRYINDEX, "dlu.timer");

	const luaL_Reg gameObj[] = {
		{ "GetTimer", &GetTimer },
		{ "GetObjectByID", &GetObjectByID },
		{ "GetZoneControlID", &GetZoneControlID },
		{ "DeleteObject", &DeleteObject },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, gameObj);
	lua_setglobal(L, "GAMEOBJ");

	const luaL_Reg level[] = {
		{ "GetSpawnerByName", &GetSpawnerByName },
		{ "GetCurrentZoneID", &GetCurrentZoneID },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, level);
	lua_setglobal(L, "LEVEL");
}
