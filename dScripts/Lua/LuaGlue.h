#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include "dCommonVars.h"
#include "lua.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

class Entity;

/**
 * Typed moves between message struct members and Lua tables, used by the generated message glue
 * (LuaMessageGlue.inc). A member type with no overload here is a compile error, on purpose.
 *
 * Reading a key the table doesn't have keeps the member's default. A number that doesn't fit an integer member (out of
 * range, NaN, or a fraction) keeps the default too, as does anything but a boolean for a bool member.
 */
namespace Lua::Glue {
	void Push(lua_State* L, bool value);
	void Push(lua_State* L, int32_t value);
	void Push(lua_State* L, uint32_t value);
	void Push(lua_State* L, int64_t value);
	void Push(lua_State* L, const std::vector<uint32_t>& value);
	void Push(lua_State* L, float value);
	void Push(lua_State* L, const std::string& value);
	void Push(lua_State* L, const std::u16string& value);
	void Push(lua_State* L, const NiPoint3& value);
	void Push(lua_State* L, const NiQuaternion& value);
	// Objects: proxies (nil for none)
	void PushObject(lua_State* L, const Entity* value);
	void PushObject(lua_State* L, LWOOBJID value);
	// A list of objects: an array of proxies (from 1)
	void PushObject(lua_State* L, const std::vector<LWOOBJID>& value);

	// Each reads table[key] into value when present
	void Read(lua_State* L, int32_t table, const char* key, bool& value);
	void Read(lua_State* L, int32_t table, const char* key, int32_t& value);
	void Read(lua_State* L, int32_t table, const char* key, uint32_t& value);
	void Read(lua_State* L, int32_t table, const char* key, int64_t& value);
	void Read(lua_State* L, int32_t table, const char* key, float& value);
	void Read(lua_State* L, int32_t table, const char* key, std::string& value);
	void Read(lua_State* L, int32_t table, const char* key, std::u16string& value);
	void Read(lua_State* L, int32_t table, const char* key, NiPoint3& value);
	void Read(lua_State* L, int32_t table, const char* key, NiQuaternion& value);
	void ReadObject(lua_State* L, int32_t table, const char* key, LWOOBJID& value);
	void ReadObject(lua_State* L, int32_t table, const char* key, Entity*& value);

	// An enum goes through its integer
	template<typename E> requires std::is_enum_v<E>
	void Push(lua_State* L, E value) { Push(L, static_cast<int32_t>(value)); }
	template<typename E> requires std::is_enum_v<E>
	void Read(lua_State* L, int32_t table, const char* key, E& value) {
		auto number = static_cast<int32_t>(value);
		Read(L, table, key, number);
		value = static_cast<E>(number);
	}
}
