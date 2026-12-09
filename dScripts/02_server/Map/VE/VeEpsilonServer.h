#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class VeEpsilonServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	const uint32_t m_ConsoleMissionID = 1220;
	const uint32_t m_ConsoleRepeatMissionID = 1225;
	const int32_t m_ConsoleBaseFlag = 1010;
	const std::string m_ConsoleGroup = "Consoles";
};
