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
#include "Zone.h"
#include "EntityInfo.h"
#include "LuaGlue.h"
#include "GeneralUtils.h"
#include "ObjectIDManager.h"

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

	// GAMEOBJ:GetObjectByID(id): the object's proxy (an ID as text, as GetID gives it, or a proxy). Text that is no
	// ID gives the empty proxy (ID 0, Exists() false), as the client parses it
	int GetObjectByID(lua_State* L) {
		Lua::Object::Push(L, Lua::Object::ToID(L, 2).value_or(LWOOBJID_EMPTY));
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

	// GAMEOBJ:GetControlledID(): the object the local player controls, which a server doesn't have: a proxy of no
	// object, so :Exists() is false
	int GetControlledID(lua_State* L) {
		Lua::Object::Push(L, LWOOBJID_EMPTY);
		return 1;
	}

	// GAMEOBJ:GenerateSpawnedID(): a fresh object ID for something a script spawns (a drop's lootID), as text
	int GenerateSpawnedID(lua_State* L) {
		const auto id = std::to_string(ObjectIDManager::GenerateObjectID());
		lua_pushlstring(L, id.data(), id.size());
		return 1;
	}

	// GAMEOBJ:GetWaypointPos(pathName, index): the position {x,y,z} of the level path's waypoint, 1-based; nil for an
	// unknown path or an index outside it
	int GetWaypointPos(lua_State* L) {
		const char* name = luaL_checkstring(L, 2);
		const auto index = static_cast<int64_t>(luaL_checknumber(L, 3));
		const auto* const zone = Game::zoneManager ? Game::zoneManager->GetZone() : nullptr;
		const auto* const path = zone && *name ? zone->GetPath(name) : nullptr;
		if (!path || index < 1 || index > static_cast<int64_t>(path->pathWaypoints.size())) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Glue::Push(L, path->pathWaypoints[index - 1].position);
		return 1;
	}

	// LEVEL:GetCinematicInfo(pathName): the camera path's total time in seconds (each waypoint's time added up). For a
	// path the level doesn't have it gives back the name, as GetPathWaypoints does
	int GetCinematicInfo(lua_State* L) {
		const char* name = luaL_checkstring(L, 2);
		const auto* const zone = Game::zoneManager ? Game::zoneManager->GetZone() : nullptr;
		const auto* const path = zone ? zone->GetPath(name) : nullptr;
		if (!path) {
			lua_pushvalue(L, 2);
			return 1;
		}
		lua_Number total = 0;
		for (const auto& waypoint : path->pathWaypoints) total += waypoint.camera.time;
		lua_pushnumber(L, total);
		return 1;
	}

	// GAMEOBJ:GetSystemTime(): the game clock in milliseconds (not wall-clock time) and the last frame's delta in seconds
	int GetSystemTime(lua_State* L) {
		lua_pushnumber(L, Game::entityManager ? Game::entityManager->GetGameTime() * 1000.0 : 0.0);
		lua_pushnumber(L, Game::entityManager ? Game::entityManager->GetFrameDelta() : 0.0f);
		return 2;
	}

	// LEVEL:GetPathWaypoints(pathName): the level path's waypoints in order, 1-based, each { pos = {x,y,z},
	// rot = {x,y,z,w} }. For a path the level doesn't have it gives back the name it was asked for, as the live game did
	int GetPathWaypoints(lua_State* L) {
		const char* name = luaL_checkstring(L, 2);
		const auto* const zone = Game::zoneManager ? Game::zoneManager->GetZone() : nullptr;
		const auto* const path = zone ? zone->GetPath(name) : nullptr;
		if (!path) {
			lua_pushvalue(L, 2);
			return 1;
		}
		lua_createtable(L, static_cast<int32_t>(path->pathWaypoints.size()), 0);
		int32_t index = 0;
		for (const auto& waypoint : path->pathWaypoints) {
			lua_createtable(L, 0, 2);
			Lua::Glue::Push(L, waypoint.position);
			lua_setfield(L, -2, "pos");
			Lua::Glue::Push(L, waypoint.rotation);
			lua_setfield(L, -2, "rot");
			lua_rawseti(L, -2, ++index);
		}
		return 1;
	}

	// RESMGR:LoadObject{ objectTemplate, x, y, z, rw, rx, ry, rz, scale, owner, configData, ... }: makes the object
	// and returns its ID as text at once. The object is the owner's child: once it has loaded, the owner hears
	// ChildLoaded{ childID, templateID } (a frame later). configData is { {"key", value}, ... } or { key = value },
	// typed as SetVar types them.
	int LoadObject(lua_State* L) {
		luaL_checktype(L, 2, LUA_TTABLE);
		if (!Game::entityManager) return 0;
		EntityInfo info{};
		Lua::Glue::Read(L, 2, "objectTemplate", info.lot);
		Lua::Glue::Read(L, 2, "x", info.pos.x);
		Lua::Glue::Read(L, 2, "y", info.pos.y);
		Lua::Glue::Read(L, 2, "z", info.pos.z);
		// A rotation given with any of its parts is taken as given; none is the identity
		for (const char* key : { "rw", "rx", "ry", "rz" }) {
			lua_getfield(L, 2, key);
			const bool given = !lua_isnil(L, -1);
			lua_pop(L, 1);
			if (!given) continue;
			info.rot = NiQuaternion(0.0f, 0.0f, 0.0f, 0.0f);
			Lua::Glue::Read(L, 2, "rw", info.rot.w);
			Lua::Glue::Read(L, 2, "rx", info.rot.x);
			Lua::Glue::Read(L, 2, "ry", info.rot.y);
			Lua::Glue::Read(L, 2, "rz", info.rot.z);
			break;
		}
		Lua::Glue::Read(L, 2, "scale", info.scale);
		LWOOBJID owner = LWOOBJID_EMPTY;
		Lua::Glue::ReadObject(L, 2, "owner", owner);
		info.spawnerID = owner;

		lua_getfield(L, 2, "configData");
		if (lua_istable(L, -1)) {
			const int32_t config = lua_gettop(L);
			lua_pushnil(L);
			while (lua_next(L, config) != 0) {
				if (lua_istable(L, -1)) {
					// { "key", value }
					lua_rawgeti(L, -1, 1);
					const char* key = lua_tostring(L, -1);
					const std::string name = key ? key : "";
					lua_pop(L, 1);
					lua_rawgeti(L, -1, 2);
					if (!name.empty()) Lua::Object::StoreConfig(L, info.settings, GeneralUtils::UTF8ToUTF16(name), lua_gettop(L));
					lua_pop(L, 1);
				} else if (lua_type(L, -2) == LUA_TSTRING) {
					// key = value
					const std::string name = lua_tostring(L, -2);
					Lua::Object::StoreConfig(L, info.settings, GeneralUtils::UTF8ToUTF16(name), lua_gettop(L));
				}
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);

		auto* const entity = Game::entityManager->CreateEntity(info, nullptr, Game::entityManager->GetEntity(owner));
		if (!entity) return 0;
		Game::entityManager->ConstructEntity(entity);
		const auto id = std::to_string(entity->GetObjectID());
		lua_pushlstring(L, id.data(), id.size());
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
		{ "GenerateSpawnedID", &GenerateSpawnedID },
		{ "GetControlledID", &GetControlledID },
		{ "GetWaypointPos", &GetWaypointPos },
		{ "GetSystemTime", &GetSystemTime },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, gameObj);
	lua_setglobal(L, "GAMEOBJ");

	const luaL_Reg level[] = {
		{ "GetSpawnerByName", &GetSpawnerByName },
		{ "GetCurrentZoneID", &GetCurrentZoneID },
		{ "GetPathWaypoints", &GetPathWaypoints },
		{ "GetCinematicInfo", &GetCinematicInfo },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, level);
	lua_setglobal(L, "LEVEL");

	const luaL_Reg resMgr[] = {
		{ "LoadObject", &LoadObject },
		{ nullptr, nullptr },
	};
	lua_newtable(L);
	SetFunctions(L, resMgr);
	lua_setglobal(L, "RESMGR");
}
