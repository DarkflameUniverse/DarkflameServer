#pragma once

#include <exception>
#include <filesystem>
#include <memory>
#include <string>

#include "CppScripts.h"
#include "lua.h"
#include "LuaVM.h"

class Entity;

namespace GameMessages {
	struct GameMsg;
}

/**
 * One of the game's original server scripts, run by the Lua engine. One per script file, shared by every object
 * running it, with one Lua state: globals are shared, per-object state lives in the objects' vars.
 *
 * A runtime error, going over the instruction budget, or a returned value that can't be converted back disables the
 * script until it is reloaded (logged once), as the original engine does.
 */
class LuaScript : public CppScripts::Script {
public:
	LuaScript(std::string scriptName, std::filesystem::path file);
	~LuaScript() override;

	// Reads the file and runs its chunk in a fresh state; false (and disabled) when it fails
	bool Load();

	const std::string& GetScriptName() const { return m_ScriptName; }
	const std::filesystem::path& GetFile() const { return m_File; }
	bool IsDisabled() const { return m_Disabled; }
	const std::string& GetDisabledReason() const { return m_DisabledReason; }
	Lua::VM* GetVM() const { return m_VM.get(); }

	// Stops the script until it is reloaded, logged once
	void Disable(const std::string& where, const std::string& error);

	// Whether the script defines a global function of this name
	bool HasFunction(const char* name) const;

	/**
	 * Calls one of the script's callbacks: name(self, ...). pushArgs pushes the arguments after self and returns how
	 * many; readResults (if any) reads the nresults results. False when the script is disabled, doesn't define it, or
	 * the call failed (which disables the script).
	 */
	template<typename PushArgs, typename ReadResults>
	bool CallCallback(const char* name, const Entity& self, PushArgs&& pushArgs, int32_t nresults, ReadResults&& readResults);
	bool CallCallback(const char* name, const Entity& self) {
		return CallCallback(name, self, [](lua_State*) { return 0; }, 0, [](lua_State*) { return true; });
	}

	// Registers every message whose on<Name> the script defines (after its chunk ran)
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	// A message the object heard: on<Name>(self, msg) with the message as a table
	bool OnMessage(Entity& self, GameMessages::GameMsg& msg);

	// Equivalent to 'function onStartup(self)'
	void OnStartup(Entity* self) override;

	// A message an object this one asked about heard: notify<Name>(self, target, msg)
	void OnNotification(Entity& self, Entity& target, GameMessages::GameMsg& msg) override;

	// The script a state belongs to (nullptr for a state no script made)
	static LuaScript* FromState(lua_State* L);

private:
	// Pushes name and self for a callback call; false (nothing pushed) when the script can't take it
	bool BeginCallback(const char* name, const Entity& self);
	// Runs the call BeginCallback set up, with nargs more arguments; disables the script on failure
	bool FinishCallback(const char* name, const Entity& self, int32_t nargs, int32_t nresults);
	void EndCallback(int32_t nresults);
	void AbortCallback(const char* name, const std::string& error);

	int32_t m_CallBase = 0;

	std::string m_ScriptName;
	std::filesystem::path m_File;
	std::unique_ptr<Lua::VM> m_VM;
	bool m_Disabled = false;
	std::string m_DisabledReason;
};

template<typename PushArgs, typename ReadResults>
bool LuaScript::CallCallback(const char* name, const Entity& self, PushArgs&& pushArgs, int32_t nresults, ReadResults&& readResults) {
	if (!BeginCallback(name, self)) return false;
	int32_t nargs = 0;
	try {
		nargs = pushArgs(GetVM()->State());
	} catch (const std::exception& e) {
		// only a Lua error outside a protected call (out of memory while pushing) gets here
		AbortCallback(name, e.what());
		return false;
	}
	if (!FinishCallback(name, self, nargs, nresults)) return false;
	const bool converted = readResults(GetVM()->State());
	EndCallback(nresults);
	if (!converted) Disable(name, "a returned value could not be converted back");
	return converted;
}
