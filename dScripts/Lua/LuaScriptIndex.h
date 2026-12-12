#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Lua {
	/**
	 * The script files the server can run, found without regard to case (the game's scripts name their files as the
	 * Windows client opened them, in any case). Keys are paths from the resource root: "scripts/ai/ag/l_x.lua".
	 */
	class ScriptIndex {
	public:
		// Indexes every .lua file under scriptsDir (the client's res/scripts folder, or one laid out like it)
		void Build(const std::filesystem::path& scriptsDir);
		void Clear() { m_Files.clear(); }

		// The file of a script path as the game names it ("scripts\ai\AG\L_X.lua"), if there is one
		std::optional<std::filesystem::path> Find(std::string_view scriptPath) const;

		// The file a require of a module name loads: the module path is scripts\?.lua, and dots in the name are folders
		std::optional<std::filesystem::path> FindModule(std::string_view moduleName) const;

		uint32_t GetSize() const { return static_cast<uint32_t>(m_Files.size()); }

		// A script path as an index key: lower case, "/" separators, no leading "./" or "/"
		static std::string Normalize(std::string_view scriptPath);

	private:
		std::unordered_map<std::string, std::filesystem::path> m_Files;
	};
}
