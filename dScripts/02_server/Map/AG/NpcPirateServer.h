#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NpcPirateServer : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};
