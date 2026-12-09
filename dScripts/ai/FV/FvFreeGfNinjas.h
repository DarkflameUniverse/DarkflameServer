#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvFreeGfNinjas : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};
