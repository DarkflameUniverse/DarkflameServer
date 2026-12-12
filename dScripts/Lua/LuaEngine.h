#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class LuaScript;

namespace Lua {
	class ScriptIndex;

	/**
	 * The server-side Lua engine: runs the game's original server scripts that have no C++ port. Off unless
	 * lua_scripts_dir names a scripts folder (the client's res/scripts, or one laid out like it).
	 *
	 * Which script an object runs (CppScripts::GetScript):
	 *  1. a script forced to Lua (lua_force_scripts, or lua_force_all=1) whose file exists: Lua;
	 *  2. a C++ port: C++ (C++ wins whenever both exist);
	 *  3. a script left out on purpose (the excluded list): nothing;
	 *  4. a script whose file exists: Lua;
	 *  5. otherwise nothing.
	 */
	namespace Engine {
		struct Settings {
			std::filesystem::path scriptsDir;
			// Script paths run as Lua even when a C++ port exists (to compare a port with the original)
			std::vector<std::string> forcedScripts;
			bool forceAll = false;
			int64_t instructionLimit = 10'000'000;
			int64_t memoryLimitBytes = 256LL * 1024 * 1024;
		};

		// Applies settings and indexes the scripts folder. Scripts made before stay alive (objects may hold them)
		// but are no longer handed out.
		void Configure(const Settings& settings);

		// Reads the settings from the world's config (lua_scripts_dir, lua_force_scripts, lua_force_all,
		// lua_instruction_limit, lua_memory_limit_mb); a relative folder is from the server's binary folder
		void ConfigureFromConfig();

		bool IsEnabled();

		// Whether a script path is forced to run as Lua
		bool IsForced(const std::string& scriptName);

		// The shared Lua script of a script path (one per file, loaded on first use), or nullptr when the engine is
		// off or there is no such file
		LuaScript* GetScript(const std::string& scriptName);

		const ScriptIndex& GetIndex();
	}
}
