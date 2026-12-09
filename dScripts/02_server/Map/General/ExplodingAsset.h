#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ExplodingAsset : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void ProgressPlayerMissions(Entity& self, Entity& player);
};
