#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NpcNpSpacemanBob : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};

