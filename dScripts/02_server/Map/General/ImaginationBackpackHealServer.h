#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ImaginationBackpackHealServer : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
};
