#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// WBL_Starflies (Portabello): the starflies start moving when the mission given here is handed in
class WblStarflies : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};
