#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * A point of interest (L_POI_MISSION.lua): whoever enters its volume has explored the place its level config names
 * (the POI setting), which the missions with an exploring task for that place count.
 */
class PoiMission : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};
