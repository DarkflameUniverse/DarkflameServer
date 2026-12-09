#include "MaestromExtracticatorServer.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "RenderComponent.h"

void MaestromExtracticatorServer::OnStartup(Entity* self) {
	float animTime = RenderComponent::PlayAnimation(self, failAnim);
	if (animTime == 0.0f) animTime = defaultTime;

	self->AddTimer("PlayFail", animTime);
	self->AddTimer("RemoveSample", destroyAfterNoSampleTime);
}

void MaestromExtracticatorServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&MaestromExtracticatorServer::OnFireEventServerSide>();
	registrar.Register<&MaestromExtracticatorServer::OnTimerDone>();
}

void MaestromExtracticatorServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (sender == nullptr) return;

	if (args == "attemptCollection") {
		Entity* player = Game::entityManager->GetEntity(self->GetSpawnerID());
		if (!player) return;

		auto missionComponent = player->GetComponent<MissionComponent>();
		if (missionComponent == nullptr) return;

		missionComponent->Progress(eMissionTaskType::SMASH, 14718);
		CollectSample(self, sender->GetObjectID());
		sender->ScheduleKillAfterUpdate();
	}
}

void MaestromExtracticatorServer::CollectSample(Entity* self, LWOOBJID sampleObj) {
	self->AddTimer("RemoveSample", PlayAnimAndReturnTime(self, collectAnim));
}

float MaestromExtracticatorServer::PlayAnimAndReturnTime(Entity* self, std::string animID) {
	return RenderComponent::PlayAnimation(self, animID);
}

void MaestromExtracticatorServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "RemoveSample") {
		self->ScheduleKillAfterUpdate();
	} else if (timerName == "PlayFail") {
		RenderComponent::PlayAnimation(self, failAnim);
	}
}
