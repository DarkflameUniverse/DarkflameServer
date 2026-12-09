#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ImgBrickConsoleQB : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void SpawnBrick(Entity* self);
	void SmashCanister(Entity* self);
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

public:
	static int32_t ResetBricks;
	static int32_t ResetConsole;
	static int32_t ResetInteract;
};
