#pragma once
#include "NtFactionSpyServer.h"
#include "02_server/Map/NT/NtBcSubmitServer.h"

class NtOverbuildServer : public NtFactionSpyServer, public NtBcSubmitServer {
	void SetVariables(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
private:
	const std::u16string m_OtherEntitiesGroupVariable = u"SpyConvo2Group";
};
