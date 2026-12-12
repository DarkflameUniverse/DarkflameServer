#pragma once

#include "Game.h"
#include "Logger.h"

// The engine's log lines; quiet when there is no logger (unit tests of the VM alone)
#define LUA_LOG(...) do { if (Game::logger) LOG(__VA_ARGS__); } while (0)
#define LUA_LOG_DEBUG(...) do { if (Game::logger) LOG_DEBUG(__VA_ARGS__); } while (0)
