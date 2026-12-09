#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgMonumentBirds : public CppScripts::Script {
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	std::u16string sOnProximityAnim = u"fly1";
	float flyRadius = 5.0f;
};
