#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvCandle : public CppScripts::Script
{
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	void BlowOutCandle(Entity* self, Entity* blower);

	static std::vector<int32_t> m_Missions;
};
