#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class CavePrisonCage : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void Setup(Entity* self, Spawner* spawner);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void SpawnCounterweight(Entity* self, Spawner* spawner);
	void GetButton(Entity* self);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	std::vector<LOT> m_Villagers = { 15851, 15866, 15922, 15924, 15927, 15929 };
	std::vector<int32_t> m_Missions = { 1801, 2039 };
};
