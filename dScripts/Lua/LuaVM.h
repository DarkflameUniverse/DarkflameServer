#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <thread>

#include "lua.h"

namespace Lua {
	/**
	 * One sandboxed Lua state. The server runs one per script file, shared by every object running that file (globals
	 * are shared, per-object state lives in the objects' vars), as the original game's engine does.
	 *
	 * Sandbox: base (no dofile/loadfile; load/loadstring accept text only), string (no dump), table, math, coroutine,
	 * and os reduced to time/clock/date. No io, package or debug. Every call from C++ is a protected call with a
	 * traceback and an instruction budget; every state of the world shares one memory budget.
	 *
	 * Main world thread only: a state is created, used and closed on the thread that made it.
	 */
	class VM {
	public:
		explicit VM(std::string name);
		~VM();
		VM(const VM&) = delete;
		VM& operator=(const VM&) = delete;

		// False when the state could not be made (the world's memory budget is spent)
		bool IsValid() const { return m_L != nullptr; }
		lua_State* State() const { return m_L; }
		const std::string& GetName() const { return m_Name; }

		/**
		 * Compiles a text chunk and pushes it as a function. Precompiled (binary) chunks are refused: they can break
		 * the VM. On failure nothing is pushed and error holds the message.
		 */
		bool Load(std::string_view code, const std::string& chunkName, std::string& error);

		/**
		 * Protected call of the function below nargs arguments on the stack, with a traceback on error and a fresh
		 * instruction budget. On success nresults values are left on the stack; on failure nothing is, and error holds
		 * the message with the traceback.
		 */
		bool Call(int32_t nargs, int32_t nresults, std::string& error);

		// Load + Call with no arguments and no results
		bool Run(std::string_view code, const std::string& chunkName, std::string& error);

		// Bytes this state holds now
		int64_t GetMemoryUsed() const { return m_Bytes; }

		// Instructions one call from C++ may run before it fails (default 10,000,000)
		static void SetInstructionLimit(int64_t limit);
		static int64_t GetInstructionLimit();

		// Bytes all states of this world may hold together (default 256 MB)
		static void SetMemoryLimit(int64_t bytes);
		static int64_t GetMemoryLimit();
		static int64_t GetTotalMemoryUsed();

		// The VM that owns a state (set in its registry at creation)
		static VM* FromState(lua_State* L);

	private:
		static void* Alloc(void* ud, void* ptr, size_t osize, size_t nsize);
		static void CountHook(lua_State* L, lua_Debug* ar);
		void OpenLibraries();
		void AssertThread() const;

		std::string m_Name;
		lua_State* m_L = nullptr;
		int64_t m_Bytes = 0;
		int64_t m_Instructions = 0;
		bool m_OverBudget = false;
		std::thread::id m_Thread;
	};
}
