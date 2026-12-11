#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * The modular platformer prototype's place piece (L_GP_place_01, notify Selected) and trash (L_GP_trash_01, notify
 * Trashed): using one tells the first object of each control group, so the active control moves its next piece here.
 */
class GpPlace : public CppScripts::Script {
public:
	explicit GpPlace(const std::string& notifyName) : m_NotifyName{ notifyName } {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
private:
	std::string m_NotifyName;
};

// L_GP_reset: tells every control to clear its pieces
class GpReset : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

// L_GP_level: the level piece joins the Level group (the client's play button lowers it)
class GpLevel : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
};
