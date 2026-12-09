#include "GfJailWalls.h"
#include "dZoneManager.h"
#include "GeneralUtils.h"
#include "eQuickBuildState.h"

void GfJailWalls::OnQuickBuildComplete(Entity* self, Entity* target) {
	const auto wall = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"Wall"));

	for (auto* spawner : Game::zoneManager->GetSpawnersByName("Jail0" + wall)) {
		spawner->Deactivate();
	}

	for (auto* spawner : Game::zoneManager->GetSpawnersByName("JailCaptain0" + wall)) {
		spawner->Deactivate();
	}
}

void GfJailWalls::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GfJailWalls::OnQuickBuildNotifyState>();
}

void GfJailWalls::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] eQuickBuildState state = event.msg.state;
	if (state != eQuickBuildState::RESETTING) return;

	const auto wall = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"Wall"));

	for (auto* spawner : Game::zoneManager->GetSpawnersByName("Jail0" + wall)) {
		spawner->Activate();
	}

	for (auto* spawner : Game::zoneManager->GetSpawnersByName("JailCaptain0" + wall)) {
		spawner->Activate();
	}
}
