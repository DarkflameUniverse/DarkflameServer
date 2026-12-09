#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class RemoveRentalGear : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);

private:
	int defaultMission = 768;	                            //mission to remove gearSets on completion
	std::vector<int> gearSets = { 14359,14321,14353,14315 };	//inventory items to remove
};

