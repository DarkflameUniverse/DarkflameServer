#include "SpecialCoinSpawner.h"
#include "CharacterComponent.h"
#include "EffectsMessages.h"

void SpecialCoinSpawner::OnStartup(Entity* self) {
	self->SetProximityRadius(1.5f, "powerupEnter");
}

void SpecialCoinSpawner::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&SpecialCoinSpawner::OnProximityUpdate>();
}

void SpecialCoinSpawner::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] const std::string name = msg.name;
	[[maybe_unused]] const std::string status = msg.status;
	if (name != "powerupEnter" && status != "ENTER") return;
	if (!entering->IsPlayer()) return;
	auto* const character = entering->GetComponent<CharacterComponent>();
	if (!character) return;
	GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"pickup", "").Send(UNASSIGNED_SYSTEM_ADDRESS);
	character->SetCoins(character->GetCoins() + this->m_CurrencyDenomination, eLootSourceType::CURRENCY);
	self->Smash(entering->GetObjectID(), eKillType::SILENT);
}
