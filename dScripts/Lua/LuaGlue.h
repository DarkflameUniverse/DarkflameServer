#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "dCommonVars.h"
#include "lua.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"
#include "magic_enum.hpp"

struct LwoNameValue;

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
	void Push(lua_State* L, const std::vector<int32_t>& value);
	void Push(lua_State* L, float value);
	void Push(lua_State* L, const std::string& value);
	void Push(lua_State* L, const std::u16string& value);
	void Push(lua_State* L, const NiPoint3& value);
	void Push(lua_State* L, const NiQuaternion& value);
	// A waypoint's actions: an array of { name = , value = }; numeric text is a number, "true" / "false" booleans, other
	// text a string, and an empty value nil (no value key)
	void Push(lua_State* L, const std::vector<std::pair<std::string, std::string>>& value);
	// A name/value list as a table keyed by name (values typed as GetVar returns them)
	void Push(lua_State* L, const LwoNameValue& value);
	// Objects: proxies (nil for none)
	void PushObject(lua_State* L, const Entity* value);
	void PushObject(lua_State* L, LWOOBJID value);
	// A list of objects: an array of proxies (from 1)
	void PushObject(lua_State* L, const std::vector<LWOOBJID>& value);

	// Each reads table[key] into value when present
	void Read(lua_State* L, int32_t table, const char* key, bool& value);
	void Read(lua_State* L, int32_t table, const char* key, int32_t& value);
	// An array of whole numbers (a faction list); anything not a table leaves it
	void Read(lua_State* L, int32_t table, const char* key, std::vector<int32_t>& value);
	void Read(lua_State* L, int32_t table, const char* key, uint32_t& value);
	void Read(lua_State* L, int32_t table, const char* key, uint16_t& value);
	void Read(lua_State* L, int32_t table, const char* key, uint8_t& value);
	void Read(lua_State* L, int32_t table, const char* key, int64_t& value);
	void Read(lua_State* L, int32_t table, const char* key, float& value);
	void Read(lua_State* L, int32_t table, const char* key, std::string& value);
	void Read(lua_State* L, int32_t table, const char* key, std::u16string& value);
	void Read(lua_State* L, int32_t table, const char* key, NiPoint3& value);
	void Read(lua_State* L, int32_t table, const char* key, NiQuaternion& value);
	// A name/value list from a table keyed by name: the table's values replace the list's, typed as SetVar types them
	void Read(lua_State* L, int32_t table, const char* key, LwoNameValue& value);
	void ReadObject(lua_State* L, int32_t table, const char* key, LWOOBJID& value);
	void ReadObject(lua_State* L, int32_t table, const char* key, Entity*& value);

	// The field's text when it is a string (an enum given by name, "PUSH" or "fromInteraction"); false otherwise
	bool ReadName(lua_State* L, int32_t table, const char* key, std::string& name);
	// Whether a name given in a script names the enum value: case and '_' are ignored
	bool NameMatches(std::string_view given, std::string_view enumName);
	// Raises the Lua error for an enum name that names no value
	[[noreturn]] void UnknownName(lua_State* L, const char* key, const std::string& name);

	// An enum goes through its integer, or is given by its name
	template<typename E> requires std::is_enum_v<E>
	void Push(lua_State* L, E value) { Push(L, static_cast<int32_t>(value)); }
	template<typename E> requires std::is_enum_v<E>
	void Read(lua_State* L, int32_t table, const char* key, E& value) {
		// An enum only declared (enum class X : T;) has no names here: include its header before the glue
		static_assert(magic_enum::enum_count<E>() > 0, "the enum's values must be visible to read it by name");
		std::string name;
		if (ReadName(L, table, key, name)) {
			for (const auto& [entry, entryName] : magic_enum::enum_entries<E>()) {
				if (!NameMatches(name, entryName)) continue;
				value = entry;
				return;
			}
			UnknownName(L, key, name);
		}
		auto number = static_cast<int32_t>(value);
		Read(L, table, key, number);
		value = static_cast<E>(number);
	}
}
