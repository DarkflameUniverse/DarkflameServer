#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class SpecialPowerupSpawner : public CppScripts::Script {
public:
	SpecialPowerupSpawner(uint32_t skillId) {
		m_SkillId = skillId;
	};
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
private:
	uint32_t m_SkillId = 0;
};
