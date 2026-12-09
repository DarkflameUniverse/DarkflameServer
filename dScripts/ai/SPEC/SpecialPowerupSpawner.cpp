#include "SpecialPowerupSpawner.h"

#include "GameMessages.h"
#include "EffectsMessages.h"
#include "SkillComponent.h"
#include "EntityManager.h"
#include "eReplicaComponentType.h"

void SpecialPowerupSpawner::OnStartup(Entity* self) {
	self->SetProximityRadius(1.5f, "powerupEnter");
	self->SetVar(u"bIsDead", false);
}

void SpecialPowerupSpawner::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&SpecialPowerupSpawner::OnProximityUpdate>();
}

void SpecialPowerupSpawner::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] const std::string name = msg.name;
	[[maybe_unused]] const std::string status = msg.status;
	if (name != "powerupEnter" && status != "ENTER") return;
	if (!entering->IsPlayer()) return;
	if (self->GetVar<bool>(u"bIsDead")) return;

	GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"pickup", "").Send(UNASSIGNED_SYSTEM_ADDRESS);

	auto skillComponent = self->GetComponent<SkillComponent>();
	if (!skillComponent) return;
	skillComponent->CastSkill(this->m_SkillId, entering->GetObjectID());

	self->SetVar(u"bIsDead", true);
	self->Smash(entering->GetObjectID(), eKillType::SILENT);
}
