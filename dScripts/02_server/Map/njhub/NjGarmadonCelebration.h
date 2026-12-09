#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NjGarmadonCelebration : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
private:
	const int32_t GarmadonCelebrationID = 23;
};
