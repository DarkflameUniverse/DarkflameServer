#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ActNinjaSensei : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	std::string m_StudentGroup = "Sensei_kids";
	LOT m_StudentLOT = 2497;
};
