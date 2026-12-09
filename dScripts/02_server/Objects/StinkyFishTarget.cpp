#include "StinkyFishTarget.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "Entity.h"

void StinkyFishTarget::OnStartup(Entity* self) {
	auto position = self->GetPosition();
	position.SetY(position.GetY() - 0.5f);
	self->SetPosition(position);
}

void StinkyFishTarget::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&StinkyFishTarget::OnSkillEventFired>();
	registrar.Register<&StinkyFishTarget::OnTimerDone>();
}

void StinkyFishTarget::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* caster = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (message != "stinkfish" || self->GetVar<bool>(u"used"))
		return;

	self->SetVar<bool>(u"used", true);
	self->SetVar<LWOOBJID>(u"player", caster->GetObjectID());

	EntityInfo entityInfo{};
	entityInfo.lot = SHARK_LOT;
	entityInfo.pos = self->GetPosition();
	entityInfo.rot = self->GetRotation();
	entityInfo.spawnerID = self->GetObjectID();
	entityInfo.settings.Insert(u"no_timed_spawn", true);

	auto* fish = Game::entityManager->CreateEntity(entityInfo);
	Game::entityManager->ConstructEntity(fish);

	self->SetVar<LWOOBJID>(u"fish", fish->GetObjectID());
	self->AddTimer("smash", 5.0f);
}

void StinkyFishTarget::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "smash") {
		const auto playerID = self->GetVar<LWOOBJID>(u"player");
		auto* fish = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"fish"));

		if (fish) {
			fish->Smash(playerID);
			self->Smash(playerID);
		}
	}
}
