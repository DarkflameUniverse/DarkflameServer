#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgJetEffectServer final : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);

	void OnQuickBuildComplete(Entity* self, Entity* target) override;

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	LWOOBJID builder;
	bool inUse;
};
