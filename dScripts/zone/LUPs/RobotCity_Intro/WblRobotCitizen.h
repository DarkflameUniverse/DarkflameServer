#ifndef __WBLROBOTCITIZEN__H__
#define __WBLROBOTCITIZEN__H__

#include "CppScripts.h"
#include "ScriptMessages.h"

class WblRobotCitizen : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

#endif  //!__WBLROBOTCITIZEN__H__
