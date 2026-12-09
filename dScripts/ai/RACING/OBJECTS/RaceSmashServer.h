#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class RaceSmashServer : public CppScripts::Script {
public:
	/**
	 * @brief When a smashable has been destroyed, this function is called.
	 *
	 * @param self The Entity that called this function.
	 * @param killer The Entity that killed this Entity.
	 */
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
};
