#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfBanana final : public CppScripts::Script
{
public:
	void SpawnBanana(Entity* self);

	void OnStartup(Entity* self) override;

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnHit(Entity* self, GameMessages::OnHit& msg);

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};
