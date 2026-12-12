#include "LuaMissing.h"

#include <algorithm>
#include <map>
#include <ranges>
#include <utility>

#include "LuaLog.h"

namespace {
	std::map<std::pair<std::string, std::string>, Lua::Missing::Entry> g_Missing;
}

void Lua::Missing::Note(const std::string& kind, const std::string& name, const std::string& script) {
	if (name.empty()) return;
	auto& entry = g_Missing[{ kind, name }];
	if (entry.count++ == 0) {
		entry.name = name;
		entry.kind = kind;
		entry.script = script;
	}
}

bool Lua::Missing::NoteError(const std::string& error, const std::string& script) {
	// Lua 5.1's wording: "attempt to call method 'X' (a nil value)", "attempt to index global 'X' (a nil value)"
	static const std::pair<const char*, const char*> patterns[] = {
		{ "attempt to call method '", "method" },
		{ "attempt to call global '", "global" },
		{ "attempt to call field '", "field" },
		{ "attempt to index global '", "global" },
	};
	for (const auto& [pattern, kind] : patterns) {
		const auto start = error.find(pattern);
		if (start == std::string::npos) continue;
		const auto nameStart = start + std::char_traits<char>::length(pattern);
		const auto nameEnd = error.find('\'', nameStart);
		if (nameEnd == std::string::npos) continue;
		// only a nil one is missing; calling a number or a string is a script bug
		if (error.compare(nameEnd, 15, "' (a nil value)") != 0) continue;
		Note(kind, error.substr(nameStart, nameEnd - nameStart), script);
		return true;
	}
	return false;
}

std::vector<Lua::Missing::Entry> Lua::Missing::List() {
	std::vector<Entry> list;
	list.reserve(g_Missing.size());
	for (const auto& entry : g_Missing | std::views::values) list.push_back(entry);
	std::ranges::stable_sort(list, [](const Entry& a, const Entry& b) { return a.count > b.count; });
	return list;
}

void Lua::Missing::Clear() {
	g_Missing.clear();
}

void Lua::Missing::LogAll() {
	const auto list = List();
	if (list.empty()) return;
	LUA_LOG("Lua scripts asked for %zu things the server doesn't have:", list.size());
	for (const auto& entry : list) {
		LUA_LOG("  %s %s: %u times, first from %s", entry.kind.c_str(), entry.name.c_str(), entry.count, entry.script.c_str());
	}
}
