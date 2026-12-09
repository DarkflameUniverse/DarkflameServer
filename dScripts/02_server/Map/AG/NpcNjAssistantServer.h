#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NpcNjAssistantServer : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);

private:
	int mailMission = 1728; //mission to get the item out of your mailbox
	int mailAchievement = 1729; // fun fact: spelled "Achivement" in the actual script
};
