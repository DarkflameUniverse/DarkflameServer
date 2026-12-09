#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NsQbImaginationStatue : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void SpawnLoot(Entity* self);
};
