#pragma once
#include "ScriptMessages.h"
#include "LuaAIScript.h"

// L_WILD_MEDUSA.lua: spawns the five snake parts around it and turns hostile once the last of them dies
class WildMedusa final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
};

// L_WILD_snake_01..05.lua: a snake part that follows the part before it and, when it dies, turns the next one hostile
class WildSnake final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;
	void OnLuaDie(Entity* self, Entity* killer) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
	void OnLuaTimerDone(Entity* self, const std::string& timerName) override;
};
