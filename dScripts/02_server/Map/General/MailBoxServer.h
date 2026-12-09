#pragma once

#include "CppScripts.h"
#include "ScriptMessages.h"

class MailBoxServer : public CppScripts::Script {
public:
	/**
	 * When a mailbox is interacted with, this method updates the player game state
	 * to be in a mailbox.
	 *
	 * @param self The object that owns this script.
	 * @param user The user that interacted with this Entity.
	 */
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};
