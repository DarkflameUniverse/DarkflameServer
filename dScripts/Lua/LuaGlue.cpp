#include "LuaGlue.h"

#include <cctype>
#include <cstdlib>
#include <ranges>
#include <set>

#include "lauxlib.h"

#include "Entity.h"
#include "GeneralUtils.h"
#include "LuaLog.h"
#include "LuaObject.h"
#include "LDFFormat.h"

namespace {
	// Pushes table[key]; false (nothing left pushed) when it is nil
	bool Field(lua_State* L, int32_t table, const char* key) {
		lua_getfield(L, table, key);
		if (!lua_isnil(L, -1)) return true;
		lua_pop(L, 1);
		return false;
	}

	void LogBadNumber(const char* key) {
		static std::set<std::string> logged;
		if (logged.insert(key).second) LUA_LOG("Lua scripts: a value for %s doesn't fit its integer field; the default is kept", key);
	}

	template<typename Int>
	void ReadInteger(lua_State* L, int32_t table, const char* key, Int& value) {
		if (!Field(L, table, key)) return;
		if (lua_isnumber(L, -1)) {
			const double number = lua_tonumber(L, -1);
			if (!std::isnan(number) && number >= static_cast<double>(std::numeric_limits<Int>::min())
				&& number <= static_cast<double>(std::numeric_limits<Int>::max()) && number == std::floor(number)) {
				value = static_cast<Int>(number);
			} else {
				LogBadNumber(key);
			}
		}
		lua_pop(L, 1);
	}

	void ReadNumberField(lua_State* L, int32_t table, const char* key, float& value) {
		lua_getfield(L, table, key);
		if (lua_isnumber(L, -1)) value = static_cast<float>(lua_tonumber(L, -1));
		lua_pop(L, 1);
	}
}

void Lua::Glue::Push(lua_State* L, bool value) {
	lua_pushboolean(L, value);
}

void Lua::Glue::Push(lua_State* L, int32_t value) {
	lua_pushnumber(L, static_cast<lua_Number>(value));
}

void Lua::Glue::Push(lua_State* L, uint32_t value) {
	lua_pushnumber(L, static_cast<lua_Number>(value));
}

void Lua::Glue::Push(lua_State* L, int64_t value) {
	lua_pushnumber(L, static_cast<lua_Number>(value));
}

void Lua::Glue::Push(lua_State* L, const std::vector<uint32_t>& value) {
	lua_createtable(L, static_cast<int32_t>(value.size()), 0);
	int32_t index = 1;
	for (const auto number : value) {
		lua_pushnumber(L, static_cast<lua_Number>(number));
		lua_rawseti(L, -2, index++);
	}
}

void Lua::Glue::Push(lua_State* L, const std::vector<int32_t>& value) {
	lua_createtable(L, static_cast<int32_t>(value.size()), 0);
	int32_t index = 1;
	for (const auto number : value) {
		lua_pushnumber(L, static_cast<lua_Number>(number));
		lua_rawseti(L, -2, index++);
	}
}

void Lua::Glue::Push(lua_State* L, float value) {
	lua_pushnumber(L, static_cast<lua_Number>(value));
}

void Lua::Glue::Push(lua_State* L, const std::string& value) {
	lua_pushlstring(L, value.data(), value.size());
}

void Lua::Glue::Push(lua_State* L, const LwoNameValue& value) {
	lua_createtable(L, 0, static_cast<int32_t>(value.values.size()));
	for (const auto& name : value.values | std::views::keys) {
		const auto text = GeneralUtils::UTF16ToWTF8(name);
		lua_pushlstring(L, text.data(), text.size());
		Lua::Object::PushVarIn(L, value.values, name);
		lua_settable(L, -3);
	}
}

void Lua::Glue::Push(lua_State* L, const std::vector<std::pair<std::string, std::string>>& value) {
	lua_createtable(L, static_cast<int32_t>(value.size()), 0);
	int32_t index = 0;
	for (const auto& [name, text] : value) {
		lua_createtable(L, 0, 2);
		Push(L, name);
		lua_setfield(L, -2, "name");
		if (!text.empty()) {
			// Plain decimal text only (no leading space, inf, nan or hex)
			const char first = text.front();
			const bool numeric = std::isdigit(static_cast<unsigned char>(first)) || first == '-' || first == '+' || first == '.';
			const bool notDecimal = text.find_first_of("xXiInN") != std::string::npos;
			char* end = nullptr;
			const double number = numeric && !notDecimal ? std::strtod(text.c_str(), &end) : 0.0;
			if (end == text.c_str() + text.size()) lua_pushnumber(L, static_cast<lua_Number>(number));
			else if (text == "true") lua_pushboolean(L, 1);
			else if (text == "false") lua_pushboolean(L, 0);
			else Push(L, text);
			lua_setfield(L, -2, "value");
		}
		lua_rawseti(L, -2, ++index);
	}
}

void Lua::Glue::Push(lua_State* L, const std::u16string& value) {
	Push(L, GeneralUtils::UTF16ToWTF8(value));
}

void Lua::Glue::Push(lua_State* L, const NiPoint3& value) {
	lua_createtable(L, 0, 3);
	Push(L, value.x);
	lua_setfield(L, -2, "x");
	Push(L, value.y);
	lua_setfield(L, -2, "y");
	Push(L, value.z);
	lua_setfield(L, -2, "z");
}

void Lua::Glue::Push(lua_State* L, const NiQuaternion& value) {
	lua_createtable(L, 0, 4);
	Push(L, value.x);
	lua_setfield(L, -2, "x");
	Push(L, value.y);
	lua_setfield(L, -2, "y");
	Push(L, value.z);
	lua_setfield(L, -2, "z");
	Push(L, value.w);
	lua_setfield(L, -2, "w");
}

void Lua::Glue::PushObject(lua_State* L, const Entity* value) {
	Lua::Object::Push(L, value);
}

// An empty ID is still a proxy, as the client pushes it: GetID() gives "0" and Exists() false
void Lua::Glue::PushObject(lua_State* L, LWOOBJID value) {
	Lua::Object::Push(L, value);
}

void Lua::Glue::PushObject(lua_State* L, const std::vector<LWOOBJID>& value) {
	lua_createtable(L, static_cast<int32_t>(value.size()), 0);
	int32_t index = 1;
	for (const auto id : value) {
		Lua::Object::Push(L, id);
		lua_rawseti(L, -2, index++);
	}
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, bool& value) {
	if (!Field(L, table, key)) return;
	// only a real boolean: a number or a string leaves the default (bSetRotation = 0 doesn't mean false)
	if (lua_isboolean(L, -1)) value = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, int32_t& value) {
	ReadInteger(L, table, key, value);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, std::vector<int32_t>& value) {
	if (!Field(L, table, key)) return;
	if (lua_istable(L, -1)) {
		value.clear();
		const auto count = static_cast<int32_t>(lua_objlen(L, -1));
		for (int32_t i = 1; i <= count; i++) {
			lua_rawgeti(L, -1, i);
			if (lua_isnumber(L, -1)) value.push_back(static_cast<int32_t>(lua_tonumber(L, -1)));
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, uint32_t& value) {
	ReadInteger(L, table, key, value);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, uint16_t& value) {
	ReadInteger(L, table, key, value);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, uint8_t& value) {
	ReadInteger(L, table, key, value);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, int64_t& value) {
	if (!Field(L, table, key)) return;
	if (lua_isnumber(L, -1)) {
		// A Lua number holds integers exactly up to 2^53; 2^63 itself is out of range
		const double number = lua_tonumber(L, -1);
		if (!std::isnan(number) && number >= -9223372036854775808.0 && number < 9223372036854775808.0 && number == std::floor(number)) {
			value = static_cast<int64_t>(number);
		} else {
			LogBadNumber(key);
		}
	}
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, float& value) {
	if (!Field(L, table, key)) return;
	if (lua_isnumber(L, -1)) value = static_cast<float>(lua_tonumber(L, -1));
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, std::string& value) {
	if (!Field(L, table, key)) return;
	if (lua_isstring(L, -1)) value.assign(lua_tostring(L, -1), lua_objlen(L, -1));
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, std::u16string& value) {
	if (!Field(L, table, key)) return;
	if (lua_isstring(L, -1)) value = GeneralUtils::UTF8ToUTF16(std::string_view(lua_tostring(L, -1), lua_objlen(L, -1)));
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, NiPoint3& value) {
	if (!Field(L, table, key)) return;
	if (lua_istable(L, -1)) {
		const int32_t t = lua_gettop(L);
		ReadNumberField(L, t, "x", value.x);
		ReadNumberField(L, t, "y", value.y);
		ReadNumberField(L, t, "z", value.z);
	}
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, NiQuaternion& value) {
	if (!Field(L, table, key)) return;
	if (lua_istable(L, -1)) {
		const int32_t t = lua_gettop(L);
		ReadNumberField(L, t, "x", value.x);
		ReadNumberField(L, t, "y", value.y);
		ReadNumberField(L, t, "z", value.z);
		ReadNumberField(L, t, "w", value.w);
	}
	lua_pop(L, 1);
}

void Lua::Glue::Read(lua_State* L, int32_t table, const char* key, LwoNameValue& value) {
	if (!Field(L, table, key)) return;
	if (lua_istable(L, -1)) {
		const int32_t t = lua_gettop(L);
		value.values.clear();
		lua_pushnil(L);
		while (lua_next(L, t) != 0) {
			// Only named values: the key is copied before it is read as text, so lua_next still has the original
			if (lua_type(L, -2) == LUA_TSTRING) {
				lua_pushvalue(L, -2);
				const auto name = GeneralUtils::UTF8ToUTF16(lua_tostring(L, -1));
				lua_pop(L, 1);
				Lua::Object::StoreConfig(L, value, name, lua_gettop(L));
			}
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);
}

void Lua::Glue::ReadObject(lua_State* L, int32_t table, const char* key, LWOOBJID& value) {
	if (!Field(L, table, key)) return;
	if (const auto id = Lua::Object::ToID(L, -1)) value = *id;
	lua_pop(L, 1);
}

void Lua::Glue::ReadObject(lua_State* L, int32_t table, const char* key, Entity*& value) {
	if (!Field(L, table, key)) return;
	value = Lua::Object::ToEntity(L, -1);
	lua_pop(L, 1);
}

bool Lua::Glue::ReadName(lua_State* L, int32_t table, const char* key, std::string& name) {
	if (!Field(L, table, key)) return false;
	const bool text = lua_type(L, -1) == LUA_TSTRING;
	if (text) name.assign(lua_tostring(L, -1), lua_objlen(L, -1));
	lua_pop(L, 1);
	return text;
}

bool Lua::Glue::NameMatches(std::string_view given, std::string_view enumName) {
	const auto next = [](std::string_view text, size_t& i) -> int {
		while (i < text.size() && text[i] == '_') i++;
		return i < text.size() ? std::tolower(static_cast<unsigned char>(text[i++])) : -1;
	};
	size_t a = 0, b = 0;
	while (true) {
		const int x = next(given, a);
		const int y = next(enumName, b);
		if (x != y) return false;
		if (x == -1) return true;
	}
}

void Lua::Glue::UnknownName(lua_State* L, const char* key, const std::string& name) {
	luaL_error(L, "%s: unknown value '%s'", key, name.c_str());
	std::abort(); // luaL_error does not return
}
