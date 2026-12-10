#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtBeamImaginationCollectors : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	// A wait of 5 to 15 s, never the same as this collector's last one
	int32_t GetRandomNum(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	int32_t m_RandMin = 5;
	int32_t m_RandMax = 15;
	std::u16string m_FxName = u"beam_collect";
};
