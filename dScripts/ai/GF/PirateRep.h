#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class PirateRep : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
private:
	const int m_PirateRepMissionID = 301;
};
