#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "RenderComponent.h"

class FvHorsemenTrigger : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);

private:
	std::vector<int32_t> m_Missions = { 854, 738, 1432, 1530, 1567, 1604 };
};
