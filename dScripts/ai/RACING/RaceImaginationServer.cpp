#include "RaceImaginationServer.h"
#include "dZoneManager.h"
#include "SpawnerMessages.h"

void StartSpawner(const std::vector<LWOOBJID>& spawners) {
	for (const auto spawner : spawners) GameMessages::SpawnerActivate().Send(spawner);
}

void RaceImaginationServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RaceImaginationServer::OnZoneLoadedInfo>();
}

void RaceImaginationServer::OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg) {
	[[maybe_unused]] const GameMessages::ZoneLoadedInfo& info = msg;
	// Spawn imagination pickups
	StartSpawner(Game::zoneManager->GetSpawnerIDsByName("ImaginationSpawn_Min"));
	if (info.maxPlayersSoft > 2) {
		StartSpawner(Game::zoneManager->GetSpawnerIDsByName("ImaginationSpawn_Med"));
	}
	if (info.maxPlayersSoft > 4) {
		StartSpawner(Game::zoneManager->GetSpawnerIDsByName("ImaginationSpawn_Max"));
	}
}
