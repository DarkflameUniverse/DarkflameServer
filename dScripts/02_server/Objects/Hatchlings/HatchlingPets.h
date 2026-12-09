#ifndef HATCHLINGPETS_H
#define HATCHLINGPETS_H

#include "CppScripts.h"
#include "ScriptMessages.h"
#include "NiPoint3.h"

class HatchlingPets : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void Wander(Entity& self, Entity& player);
};

#endif  //!HATCHLINGPETS_H
