#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtBeamImaginationCollectors : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	int32_t GetRandomNum();
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	int32_t m_LastRandom = 0;
	int32_t m_RandMin = 5;
	int32_t m_RandMax = 15;
	std::u16string m_FxName = u"beam_collect";
};
