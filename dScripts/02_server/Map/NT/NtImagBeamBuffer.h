#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtImagBeamBuffer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	std::vector<LWOOBJID> m_EntitiesInProximity = {};
};
