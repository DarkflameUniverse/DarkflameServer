#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// Plays a sparkle effect on anything that touches this phantom physics object.
class ForceFieldEffect : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};
