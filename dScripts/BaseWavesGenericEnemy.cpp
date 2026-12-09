#include "BaseWavesGenericEnemy.h"
#include "dZoneManager.h"

void BaseWavesGenericEnemy::OnStartup(Entity* self) {
	self->SetNetworkVar<uint32_t>(u"points", GetPoints());
}

void BaseWavesGenericEnemy::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&BaseWavesGenericEnemy::OnDie>();
}

void BaseWavesGenericEnemy::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	auto* zoneControlObject = Game::zoneManager->GetZoneControlObject();
	if (zoneControlObject != nullptr) {
		zoneControlObject->OnFireEventServerSide(killer, "Survival_Update", GetPoints());
	}
}
