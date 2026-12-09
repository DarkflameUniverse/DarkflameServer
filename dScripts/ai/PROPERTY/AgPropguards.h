#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgPropguards : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
private:
	static int32_t GetFlagForMission(uint32_t missionID);
};
