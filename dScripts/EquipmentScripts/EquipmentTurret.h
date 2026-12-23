#pragma once
#include "CppScripts.h"

/**
 * Server side of scripts\EquipmentScripts\TURRET.lua, used by the engineer turrets and the Valiant Cleaner.
 * Only the status immunity is ported. The Lua's build and lifetime timers are not.
 */
class EquipmentTurret : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
};
