#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgPropGuard final : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);

private:
	std::vector<int> gearSets = { 14359,14321,14353,14315 };
};
