#include "AgJetEffectServer.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "SkillComponent.h"
#include "eReplicaComponentType.h"
#include "RenderComponent.h"

void AgJetEffectServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgJetEffectServer::OnUse>();
	registrar.Register<&AgJetEffectServer::OnTimerDone>();
}

void AgJetEffectServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// In use until the cinematic is done (the console's "isInUse" self variable, as the original script)
	if (self->GetVar<bool>(u"isInUse") || self->GetLOT() != 6859) return;
	GameMessages::NotifyClientObject(self->GetObjectID(), u"toggleInUse", 1, 0, LWOOBJID_EMPTY, "").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->SetVar<bool>(u"isInUse", true);

	auto entities = Game::entityManager->GetEntitiesInGroup("Jet_FX");
	if (entities.empty()) return;
	GameMessages::PlayFXEffect(entities.at(0)->GetObjectID(), 641, u"create", "radarDish").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->AddTimer("radarDish", 2.0f);
	self->AddTimer("PlayEffect", 2.5f);
	self->AddTimer("CineDone", 7.5f + 5.0f); // 7.5f is time the cinematic takes to play
}

void AgJetEffectServer::OnQuickBuildComplete(Entity* self, Entity* target) {
	if (self->GetLOT() != 6209) return;
	auto entities = Game::entityManager->GetEntitiesInGroup("Jet_FX");
	if (entities.empty()) return;
	RenderComponent::PlayAnimation(entities.at(0), u"jetFX");

	// So we can give kill credit to person who build this (this radar's builder only)
	self->SetVar<LWOOBJID>(u"builder", target->GetObjectID());

	auto groups = self->GetGroups();
	if (!groups.empty() && groups.at(0) == "Base_Radar") {
		self->AddTimer("PlayEffect", 2.5f);
		self->AddTimer("CineDone", 7.5f + 5.0f); // 7.5f is time the cinematic takes to play
	}
}

void AgJetEffectServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "radarDish") {
		GameMessages::StopFXEffect(self->GetObjectID(), true, "radarDish").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (timerName == "PlayEffect") {
		auto entities = Game::entityManager->GetEntitiesInGroup("mortarMain");
		if (entities.empty()) return;

		const auto selected = GeneralUtils::GenerateRandomNumber<int>(0, entities.size() - 1);
		auto* mortar = entities.at(selected);

		// so we give proper credit to the builder for the kills from this skill
		mortar->SetOwnerOverride(self->GetVar<LWOOBJID>(u"builder"));

		auto* skillComponent = mortar->GetComponent<SkillComponent>();
		if (skillComponent) skillComponent->CastSkill(318);
	} else if (timerName == "CineDone") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"toggleInUse", -1, 0, LWOOBJID_EMPTY, "").Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->SetVar<bool>(u"isInUse", false);
	}
}
