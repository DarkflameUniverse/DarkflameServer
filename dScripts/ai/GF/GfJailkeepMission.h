#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfJailkeepMission final : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};
