#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NsGetFactionMissionServer : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnRespondToMission(Entity* self, GameMessages::RespondToMissionEvent& event);
};
