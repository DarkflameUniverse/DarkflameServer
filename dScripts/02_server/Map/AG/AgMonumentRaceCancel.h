#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgMonumentRaceCancel : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};
