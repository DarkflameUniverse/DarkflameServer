#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmTemplateSkillVolume : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
};
