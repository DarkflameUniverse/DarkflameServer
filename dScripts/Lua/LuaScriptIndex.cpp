#include "LuaScriptIndex.h"

#include <system_error>

#include "LuaLog.h"

std::string Lua::ScriptIndex::Normalize(std::string_view scriptPath) {
	std::string key;
	key.reserve(scriptPath.size());
	for (const char c : scriptPath) {
		if (c == '\\') key += '/';
		else if (c >= 'A' && c <= 'Z') key += static_cast<char>(c - 'A' + 'a');
		else key += c;
	}
	while (key.starts_with("./")) key.erase(0, 2);
	while (key.starts_with("/")) key.erase(0, 1);
	return key;
}

void Lua::ScriptIndex::Build(const std::filesystem::path& scriptsDir) {
	m_Files.clear();
	std::error_code ec;
	if (scriptsDir.empty() || !std::filesystem::is_directory(scriptsDir, ec)) return;

	auto it = std::filesystem::recursive_directory_iterator(scriptsDir, std::filesystem::directory_options::skip_permission_denied, ec);
	for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
		if (!it->is_regular_file(ec)) continue;
		const auto& path = it->path();
		if (Normalize(path.extension().string()) != ".lua") continue;
		const auto relative = std::filesystem::relative(path, scriptsDir, ec);
		if (ec) continue;
		const auto key = "scripts/" + Normalize(relative.generic_string());
		// Two files differing only in case: the first one found stays (logged, the owner should remove one)
		const auto [existing, added] = m_Files.try_emplace(key, path);
		if (!added) LUA_LOG("Lua scripts: %s and %s differ only in case; using the first", existing->second.string().c_str(), path.string().c_str());
	}
	if (ec) LUA_LOG("Lua scripts: reading %s stopped early: %s", scriptsDir.string().c_str(), ec.message().c_str());
}

std::optional<std::filesystem::path> Lua::ScriptIndex::Find(std::string_view scriptPath) const {
	const auto it = m_Files.find(Normalize(scriptPath));
	if (it == m_Files.end()) return std::nullopt;
	return it->second;
}

std::optional<std::filesystem::path> Lua::ScriptIndex::FindModule(std::string_view moduleName) const {
	std::string name(moduleName);
	for (auto& c : name) if (c == '.') c = '/';
	return Find("scripts/" + name + ".lua");
}
