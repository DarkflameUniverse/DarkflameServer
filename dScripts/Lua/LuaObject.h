#pragma once

#include <cstdint>
#include <optional>

#include "dCommonVars.h"
#include "LDFFormat.h"
#include "lua.h"
#include "lauxlib.h"

class Entity;

/**
 * Game objects as scripts see them: a proxy holding the object's ID (never the object itself), looked up again on
 * every use, compared by ID. Methods: GetID, Exists, GetVar, SetVar, DeleteVar. A method name the server doesn't know
 * logs once and returns nil (scripts treat nil as false).
 */
namespace Lua::Object {
	// Sets up the proxy type in a state (once per state)
	// extra: more methods (ending with a null entry), for the ones that need the running script
	void Register(lua_State* L, const luaL_Reg* extra = nullptr);

	void Push(lua_State* L, LWOOBJID id);
	void Push(lua_State* L, const Entity* entity);

	// The object ID a value names: a proxy, or the text of an ID (what GetID gives)
	std::optional<LWOOBJID> ToID(lua_State* L, int32_t index);

	// The live object a value names, or nullptr
	Entity* ToEntity(lua_State* L, int32_t index);

	// Pushes the value of an object var as GetVar gives it (nil when unset)
	void PushVar(lua_State* L, const Entity& entity, const std::u16string& name);
	// GetNetworkVar: the same, from the object's network vars
	void PushNetworkVar(lua_State* L, const Entity& entity, const std::u16string& name);
	void PushVarIn(lua_State* L, const LwoNameValue::ValueType& vars, const std::u16string& name);

	// Stores the value at index as an object var, as SetVar does (nil removes it). Raises a Lua error for a nested table.
	void SetVar(lua_State* L, Entity& entity, const std::u16string& name, int32_t index);
	// SetNetworkVar: the same typing, into the object's network vars, sent to the clients that have the object
	void SetNetworkVar(lua_State* L, Entity& entity, const std::u16string& name, int32_t index);
	// The same typing, into config data (RESMGR:LoadObject's configData)
	void StoreConfig(lua_State* L, LwoNameValue& config, const std::u16string& name, int32_t index);
}
