#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtVentureSpeedPadServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
private:
	const std::vector<int32_t> m_MissionsToUpdate = { 1047, 1330, 1331, 1332 };
};
