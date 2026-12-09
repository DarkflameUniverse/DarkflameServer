#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfTikiTorch : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
private:
	void LightTorch(Entity* self);

	LOT m_imaginationlot = 935;
	int32_t m_numspawn = 3;
	std::vector<int> m_missions = { 472, 1429, 1527, 1564, 1601 };
};
