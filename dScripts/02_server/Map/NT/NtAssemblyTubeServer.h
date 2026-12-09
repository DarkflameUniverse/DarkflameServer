#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtAssemblyTubeServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void RunAssemblyTube(Entity* self, Entity* player);
	void TeleportPlayer(Entity* self, Entity* player);
	void UnlockPlayer(Entity* self, Entity* player);

private:
	std::map<LWOOBJID, bool> m_TeleportingPlayerTable;
};
