#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtVentureCannonServer : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void EnterCannonEnded(Entity* self, Entity* player);
	void ExitCannonEnded(Entity* self, Entity* player);
	void UnlockCannonPlayer(Entity* self, Entity* player);
	void FirePlayer(Entity* self, Entity* player);
};
