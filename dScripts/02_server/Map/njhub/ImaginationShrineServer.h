#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "02_server/Map/General/BaseInteractDropLootServer.h"

class ImaginationShrineServer : public BaseInteractDropLootServer
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

