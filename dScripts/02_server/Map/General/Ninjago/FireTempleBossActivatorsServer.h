#pragma once
#include "ScriptMessages.h"
#include "NjRailActivatorsServer.h"

// L_FIRETEMPLE_BOSS_ACTIVATORS_SERVER.lua (LOTs 16906-16910): the Fire Temple boss room's rail activators. Used once
// built, they work as any rail activator, then tell the boss manager (group BossManager) which spawner node they
// stand at (ActivatorUsed, param1 = spawner_node_id).
class FireTempleBossActivatorsServer : public NjRailActivatorsServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};
