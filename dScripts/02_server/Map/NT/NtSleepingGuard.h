#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtSleepingGuard final : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	std::vector<int32_t> m_ValidEmotes = { 175,372,354,356,374,115,210,373,392,352,364,69,174,386,375,384,376,385,393,383 };
};
