#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NsJohnnyMissionServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};
