#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_ZONE_FIRE_TEMPLE_SERVER.lua: the Fire Temple instance's zone script. Each player gets the activity close button;
// using it asks to confirm leaving (UI_EULA_CONFIRM_EXIT_LINE2), and yes takes the button away and sends the player
// to the last zone that is not an instance.
class ZoneFireTempleServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg);
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);
	static void ToggleActivityCloseButton(Entity* player, bool show);
};
