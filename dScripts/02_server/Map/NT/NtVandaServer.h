#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "NtBcSubmitServer.h"

class NtVandaServer : public NtBcSubmitServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	const uint32_t m_AlienPartMissionID = 1183;
	const std::vector<LOT> m_AlienPartLots = { 12479, 12480, 12481 };
};
