#pragma once

#include <exception>
#include <filesystem>
#include <map>
#include <set>
#include <memory>
#include <string>

#include "CppScripts.h"
#include "dCommonVars.h"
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

	/**
	 * Stops the script until it is reloaded, logged once. When the script has a C++ port, every object running it
	 * moves to the C++ script next frame (see FallBack).
	 */
	void Disable(const std::string& where, const std::string& error);

	// A timer the script started on an object (timer:AddTimerWithCancel), cancelled if the object falls back to C++
	void NoteTimer(LWOOBJID object, const std::string& name) { m_TimerNames[object].insert(name); }

	// Whether the script defines a global function of this name
	bool HasFunction(const char* name) const;

	/**
	 * Calls one of the script's callbacks: name(self, ...). pushArgs pushes the arguments after self and returns how
	 * many; readResults (if any) reads the nresults results. False when the script is disabled, doesn't define it, or
	 * the call failed (which disables the script).
	 */
	// Where a callback's function is looked up: the global of its name; a message's, through the object's state
	// machine when it has one (sub-state table, state table, global); or the field of one global table
	enum class Lookup : uint8_t { GLOBAL, MESSAGE, TABLE };

	template<typename PushArgs, typename ReadResults>
	bool CallCallback(const char* name, const Entity& self, PushArgs&& pushArgs, int32_t nresults, ReadResults&& readResults,
		Lookup lookup = Lookup::GLOBAL, const std::string& table = {});
	bool CallCallback(const char* name, const Entity& self) {
		return CallCallback(name, self, [](lua_State*) { return 0; }, 0, [](lua_State*) { return true; });
	}

	// Registers every message whose on<Name> the script defines (after its chunk ran)
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	// A message the object heard: on<Name>(self, msg) with the message as a table
	bool OnMessage(Entity& self, GameMessages::GameMsg& msg);

	// The state machine's messages (AddMessage): a handler for each that has a Lua callback
	void RegisterNamedMessages(const std::vector<std::string>& names, CppScripts::ScriptRegistrar& registrar) override;

	// A state's onEnter / onExit: table.function(self)
	void OnStateFunction(Entity& self, const std::string& table, const char* function) override;

	// Equivalent to 'function onStartup(self)'
	void OnStartup(Entity* self) override;

	// onRebuildComplete(self, { rebuildID, userID, fDuration }): a server-only message with no network ID, so the
	// quick build's script hook calls it
	void OnQuickBuildComplete(Entity* self, Entity* target) override;

	// onPlayerResurrected(self, { playerID }) and onZonePropertyRented(self, { playerID }): called from their C++ hooks
	void OnPlayerResurrected(Entity* self, Entity* player) override;
	void OnZonePropertyRented(Entity* self, Entity* renter) override;

	// onZonePropertyEditBegin(self, {}) and onZonePropertyEditEnd(self, {}): called from their C++ hooks
	void OnZonePropertyEditBegin(Entity* self) override;
	void OnZonePropertyEditEnd(Entity* self) override;

	// onObjectActivated(self, { activatorID, objectActivatedID, componentID }) and onObjectDeactivated(self,
	// { deactivatorID, objectActivatedID }): a server-only message with no network ID, so the switch's script hook calls
	// them
	void OnObjectActivated(Entity* self, Entity* activator, int32_t componentID) override;
	void OnObjectDeactivated(Entity* self, Entity* deactivator) override;

	// onModularBuildExit(self, { playerID, bCompleted, vLOTsUsed }): a server-only message with no network ID, so the
	// modular build's script hook calls it
	void OnModularBuildExit(Entity* self, Entity* player, bool bCompleted, std::vector<LOT> modules) override;

	// A message an object this one asked about heard: notify<Name>(self, target, msg)
	void OnNotification(Entity& self, Entity& target, GameMessages::GameMsg& msg) override;

	// The script a state belongs to (nullptr for a state no script made)
	static LuaScript* FromState(lua_State* L);

private:
	// Pushes name and self for a callback call; false (nothing pushed) when the script can't take it
	bool BeginCallback(const char* name, const Entity& self, Lookup lookup = Lookup::GLOBAL, const std::string& table = {});
	// Pushes table[name] when it is a function (true), else leaves the stack as it was
	bool PushTableFunction(const std::string& table, const char* name);
	// Runs the call BeginCallback set up, with nargs more arguments; disables the script on failure
	bool FinishCallback(const char* name, const Entity& self, int32_t nargs, int32_t nresults);
	void EndCallback(int32_t nresults);
	void AbortCallback(const char* name, const std::string& error);

	/**
	 * The script turned itself off: objects running it move to its C++ port, if it has one, one frame later (never
	 * inside the message dispatch the error happened in). Per object: the timers the Lua script started and the
	 * notification requests it made are cancelled, the C++ script takes over the script component, and its OnStartup
	 * runs unless the object's startup is still to come (then it runs the C++ one itself). Object vars the Lua script
	 * set stay. The message the Lua script failed on is not given to the C++ script.
	 */
	void FallBack();
	void SwitchToCpp(Entity& entity, CppScripts::Script& cpp);

	int32_t m_CallBase = 0;
	std::map<LWOOBJID, std::set<std::string>> m_TimerNames;

	std::string m_ScriptName;
	std::filesystem::path m_File;
	std::unique_ptr<Lua::VM> m_VM;
	bool m_Disabled = false;
	std::string m_DisabledReason;
};

template<typename PushArgs, typename ReadResults>
bool LuaScript::CallCallback(const char* name, const Entity& self, PushArgs&& pushArgs, int32_t nresults, ReadResults&& readResults,
	const Lookup lookup, const std::string& table) {
	// A callback can run inside another (a SetState sent from a handler): the outer call's base comes back after
	struct BaseGuard {
		int32_t& base;
		int32_t saved;
		~BaseGuard() { base = saved; }
	} guard{ m_CallBase, m_CallBase };
	if (!BeginCallback(name, self, lookup, table)) return false;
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
