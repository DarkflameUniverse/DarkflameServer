#include "GfJailWalls.h"
#include "dZoneManager.h"
#include "GeneralUtils.h"
#include "eQuickBuildState.h"
#include "SpawnerMessages.h"

void GfJailWalls::OnQuickBuildComplete(Entity* self, Entity* target) {
	const auto wall = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"Wall"));

	for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName("Jail0" + wall)) {
		GameMessages::SpawnerDeactivate().Send(spawner);
	}

	for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName("JailCaptain0" + wall)) {
		GameMessages::SpawnerDeactivate().Send(spawner);
	}
}

void GfJailWalls::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GfJailWalls::OnQuickBuildNotifyState>();
}

void GfJailWalls::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] eQuickBuildState state = event.msg.state;
	if (state != eQuickBuildState::RESETTING) return;

	const auto wall = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"Wall"));

	for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName("Jail0" + wall)) {
		GameMessages::SpawnerActivate().Send(spawner);
	}

	for (const auto spawner : Game::zoneManager->GetSpawnerIDsByName("JailCaptain0" + wall)) {
		GameMessages::SpawnerActivate().Send(spawner);
	}
}
