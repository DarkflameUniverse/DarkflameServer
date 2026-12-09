#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class CatapultBaseServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};
