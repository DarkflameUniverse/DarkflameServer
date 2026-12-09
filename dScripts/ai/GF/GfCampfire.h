#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfCampfire : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
private:
	int32_t m_skillCastId = 43;
	int32_t FIRE_COOLDOWN = 2;
};
