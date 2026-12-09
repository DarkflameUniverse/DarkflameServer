#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// Plays the launch effect when a player talks to the jetpack NPC.
class NpcNpJetpackGuy : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};
