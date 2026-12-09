#pragma once
#include "NtFactionSpyServer.h"
#include "02_server/Map/NT/NtBcSubmitServer.h"

class NtHaelServer : public NtFactionSpyServer, public NtBcSubmitServer {
	void SetVariables(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
};
