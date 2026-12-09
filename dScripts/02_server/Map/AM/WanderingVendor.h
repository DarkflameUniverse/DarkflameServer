#ifndef __WANDERINGVENDOR__H__
#define __WANDERINGVENDOR__H__

#include "CppScripts.h"
#include "ScriptMessages.h"

class WanderingVendor : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

#endif  //!__WANDERINGVENDOR__H__
