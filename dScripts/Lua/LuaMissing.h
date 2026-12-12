#pragma once

#include <cstdint>
#include <string>
#include <vector>

/**
 * The script API the server doesn't have yet, as the Lua scripts of this world asked for it: object methods that
 * aren't there (they return nil) and the names in "attempt to call method/global/field 'X'" and "attempt to index
 * global 'X'" errors. Logged when the world shuts down and listed by the luamissing command, so the missing functions
 * can be added. Main thread only.
 */
namespace Lua::Missing {
	struct Entry {
		std::string name;
		// "method", "global" or "field"
		std::string kind;
		uint32_t count = 0;
		// The first script that asked
		std::string script;
	};

	void Note(const std::string& kind, const std::string& name, const std::string& script);
	// Notes the name a Lua error message names, if it names a missing one; returns whether it did
	bool NoteError(const std::string& error, const std::string& script);
	// Most asked first, then by name
	std::vector<Entry> List();
	void Clear();
	// One log line per name (nothing when none are missing)
	void LogAll();
}
