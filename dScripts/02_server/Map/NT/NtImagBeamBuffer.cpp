#include "NtImagBeamBuffer.h"
#include "EntityManager.h"
#include "SkillComponent.h"

void NtImagBeamBuffer::OnStartup(Entity* self) {
	self->SetProximityRadius(100, "ImagZone");

	self->AddTimer("BuffImag", 2.0f);
}

void NtImagBeamBuffer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtImagBeamBuffer::OnProximityUpdate>();
	registrar.Register<&NtImagBeamBuffer::OnTimerDone>();
}

void NtImagBeamBuffer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name != "ImagZone" || !entering->IsPlayer()) {
		return;
	}

	// The players in this beam's radius (a self variable: each beam buffs its own players)
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"playersInZone");
	const auto iter = std::find(players.begin(), players.end(), entering->GetObjectID());
	if (status == "ENTER" && iter == players.end()) {
		players.push_back(entering->GetObjectID());
	} else if (status == "LEAVE" && iter != players.end()) {
		players.erase(iter);
	}
	self->SetVar<std::vector<LWOOBJID>>(u"playersInZone", players);
}

void NtImagBeamBuffer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "BuffImag") {
		return;
	}

	auto* skillComponent = self->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	const auto players = self->GetVar<std::vector<LWOOBJID>>(u"playersInZone");
	for (const auto entityID : players) {
		auto* entity = Game::entityManager->GetEntity(entityID);

		if (entity == nullptr) {
			continue;
		}

		skillComponent->CalculateBehavior(1311, 30235, entityID, true);
	}

	self->AddTimer("BuffImag", 2.0f);
}
