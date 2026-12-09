#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmDrawBridge : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	void MoveBridgeDown(Entity* self, Entity* bridge, bool down);
	void NotifyDie(Entity* self, Entity* other);

	Entity* GetBridge(Entity* self);
};
