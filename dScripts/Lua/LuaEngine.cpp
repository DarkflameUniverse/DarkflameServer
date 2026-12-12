#include "LuaEngine.h"

#include <memory>
#include <set>
#include <unordered_map>

#include "BinaryPathFinder.h"
#include "dConfig.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "LuaLog.h"
#include "LuaScript.h"
#include "LuaScriptIndex.h"
#include "LuaVM.h"

namespace {
	bool g_Configured = false;
	Lua::Engine::Settings g_Settings;
	Lua::ScriptIndex g_Index;
	std::set<std::string> g_Forced;
	// One script per file (by index key)
	std::unordered_map<std::string, std::unique_ptr<LuaScript>> g_Scripts;
	// Scripts of an earlier configuration: objects may still point at them
	std::vector<std::unique_ptr<LuaScript>> g_Retired;

	void EnsureConfigured() {
		if (!g_Configured && Game::config) Lua::Engine::ConfigureFromConfig();
	}
}

void Lua::Engine::Configure(const Settings& settings) {
	g_Configured = true;
	g_Settings = settings;
	VM::SetInstructionLimit(settings.instructionLimit);
	VM::SetMemoryLimit(settings.memoryLimitBytes);
	g_Forced.clear();
	for (const auto& name : settings.forcedScripts) {
		if (!name.empty()) g_Forced.insert(ScriptIndex::Normalize(name));
	}
	for (auto& [key, script] : g_Scripts) g_Retired.push_back(std::move(script));
	g_Scripts.clear();
	g_Index.Build(settings.scriptsDir);
	if (!settings.scriptsDir.empty()) {
		LUA_LOG("Lua scripts: %u files in %s", g_Index.GetSize(), settings.scriptsDir.string().c_str());
	}
}

void Lua::Engine::ConfigureFromConfig() {
	Settings settings;
	if (!Game::config) {
		Configure(settings);
		return;
	}
	const auto& dir = Game::config->GetValue("lua_scripts_dir");
	if (!dir.empty()) {
		settings.scriptsDir = dir;
		if (settings.scriptsDir.is_relative()) settings.scriptsDir = BinaryPathFinder::GetBinaryDir() / settings.scriptsDir;
	}
	for (const auto& name : GeneralUtils::SplitString(Game::config->GetValue("lua_force_scripts"), ',')) {
		const auto first = name.find_first_not_of(" \t");
		if (first == std::string::npos) continue;
		settings.forcedScripts.push_back(name.substr(first, name.find_last_not_of(" \t") - first + 1));
	}
	settings.forceAll = Game::config->GetValue("lua_force_all") == "1";
	settings.instructionLimit = Game::config->GetValue<int64_t>("lua_instruction_limit", settings.instructionLimit);
	const auto memoryMb = Game::config->GetValue<int64_t>("lua_memory_limit_mb", 256);
	settings.memoryLimitBytes = (memoryMb > 0 ? memoryMb : 256) * 1024 * 1024;
	Configure(settings);
}

bool Lua::Engine::IsEnabled() {
	EnsureConfigured();
	return g_Index.GetSize() > 0;
}

bool Lua::Engine::IsForced(const std::string& scriptName) {
	EnsureConfigured();
	if (scriptName.empty() || !IsEnabled()) return false;
	return g_Settings.forceAll || g_Forced.contains(ScriptIndex::Normalize(scriptName));
}

LuaScript* Lua::Engine::GetScript(const std::string& scriptName) {
	EnsureConfigured();
	if (scriptName.empty() || !IsEnabled()) return nullptr;
	const auto key = ScriptIndex::Normalize(scriptName);
	if (const auto it = g_Scripts.find(key); it != g_Scripts.end()) return it->second.get();
	const auto file = g_Index.Find(key);
	if (!file) return nullptr;
	auto script = std::make_unique<LuaScript>(scriptName, *file);
	script->Load();
	return g_Scripts.emplace(key, std::move(script)).first->second.get();
}

const Lua::ScriptIndex& Lua::Engine::GetIndex() {
	return g_Index;
}
