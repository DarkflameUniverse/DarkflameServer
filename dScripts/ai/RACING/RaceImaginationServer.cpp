#include "RaceImaginationServer.h"
#include "dZoneManager.h"

void StartSpawner(const std::vector<Spawner*>& spawner) {
	for (auto* const entity : spawner) {
		entity->Activate();
	}
}

void RaceImaginationServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RaceImaginationServer::OnZoneLoadedInfo>();
}

void RaceImaginationServer::OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg) {
	[[maybe_unused]] const GameMessages::ZoneLoadedInfo& info = msg;
	// Spawn imagination pickups
	StartSpawner(Game::zoneManager->GetSpawnersByName("ImaginationSpawn_Min"));
	if (info.maxPlayersSoft > 2) {
		StartSpawner(Game::zoneManager->GetSpawnersByName("ImaginationSpawn_Med"));
	}
	if (info.maxPlayersSoft > 4) {
		StartSpawner(Game::zoneManager->GetSpawnersByName("ImaginationSpawn_Max"));
	}
}
