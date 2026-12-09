#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GrowingFlower : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	static const std::vector<uint32_t> achievementIDs;
	constexpr static const float aliveTime = 16.0f;
};
