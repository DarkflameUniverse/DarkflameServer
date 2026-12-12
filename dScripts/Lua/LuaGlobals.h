#pragma once

#include "lua.h"

/**
 * The engine's global objects: GAMEOBJ (GetTimer, GetObjectByID ...). Set up once per state.
 *
 * GAMEOBJ:GetTimer() gives the timer object: AddTimerWithCancel(time, name, obj) starts a timer on obj (its script
 * hears onTimerDone with msg.name), CancelTimer(name, obj), CancelAllTimers(obj).
 */
namespace Lua::Globals {
	void Register(lua_State* L);
}
