#pragma once
#include "LuaAIScript.h"

// L_WILD_MEDUSA.lua: spawns the five snake parts around it and turns hostile once the last of them dies
class WildMedusa final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;
	void OnNotifyObject(Entity* self, Entity* sender, const std::string& name, int32_t param1 = 0, int32_t param2 = 0) override;
};

// L_WILD_snake_01..05.lua: a snake part that follows the part before it and, when it dies, turns the next one hostile
class WildSnake final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;
	void OnLuaDie(Entity* self, Entity* killer) override;
	void OnNotifyObject(Entity* self, Entity* sender, const std::string& name, int32_t param1 = 0, int32_t param2 = 0) override;
	void OnLuaTimerDone(Entity* self, const std::string& timerName) override;
};
