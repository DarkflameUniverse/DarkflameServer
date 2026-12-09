#pragma once
#include "ScriptMessages.h"
#include "NtFactionSpyServer.h"
#include "02_server/Map/NT/NtBcSubmitServer.h"

class NtDukeServer : public NtFactionSpyServer, public NtBcSubmitServer {
	void SetVariables(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	const uint32_t m_SwordMissionID = 1448;
	const LOT m_SwordLot = 13777;
};
