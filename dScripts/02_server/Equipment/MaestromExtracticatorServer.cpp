#include "MaestromExtracticatorServer.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "RenderComponent.h"
#include "Logger.h"

void MaestromExtracticatorServer::OnStartup(Entity* self) {
	float animTime = RenderComponent::PlayAnimation(self, failAnim);
	if (animTime == 0.0f) animTime = defaultTime;

	self->AddTimer("PlayFail", animTime);
	self->AddTimer("RemoveSample", destroyAfterNoSampleTime);
}

void MaestromExtracticatorServer::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	auto* const sender = Game::entityManager->GetEntity(event.senderID);
	if (sender == nullptr) return;

	if (event.args == "attemptCollection") {
		// The sender comes from the client and is about to be killed, so it has to be a sample
		if (sender->GetLOT() != sampleLOT) {
			LOG("Extracticator %llu was told to collect %llu (LOT %i), which is not a maelstrom sample", self.GetObjectID(), sender->GetObjectID(), sender->GetLOT());
			return;
		}

		Entity* owner = Game::entityManager->GetEntity(self.GetSpawnerID());
		if (!owner) return;

		auto missionComponent = owner->GetComponent<MissionComponent>();
		if (missionComponent == nullptr) return;

		missionComponent->Progress(eMissionTaskType::SMASH, sampleLOT);
		CollectSample(&self, sender->GetObjectID());
		sender->ScheduleKillAfterUpdate();
	}
}

void MaestromExtracticatorServer::CollectSample(Entity* self, LWOOBJID sampleObj) {
	self->AddTimer("RemoveSample", PlayAnimAndReturnTime(self, collectAnim));
}

float MaestromExtracticatorServer::PlayAnimAndReturnTime(Entity* self, std::string animID) {
	return RenderComponent::PlayAnimation(self, animID);
}

void MaestromExtracticatorServer::OnTimerDone(Entity* self, std::string timerName) {
	if (timerName == "RemoveSample") {
		self->ScheduleKillAfterUpdate();
	} else if (timerName == "PlayFail") {
		RenderComponent::PlayAnimation(self, failAnim);
	}
}
