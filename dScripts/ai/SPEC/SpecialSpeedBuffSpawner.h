#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class SpecialSpeedBuffSpawner : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
private:
	uint32_t m_SkillId = 500;
};
