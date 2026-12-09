#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtParadoxPanelServer : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
private:
	std::u16string shockAnim = u"knockback-recovery";
	float fxTime = 2.0;
	std::vector<int32_t> tPlayerOnMissions = { 1278, 1279, 1280, 1281 };
};

