#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "PossessorComponent.h"
#include "RaceImaginePowerup.h"
#include "GeneralUtils.h"
#include "eRacingTaskParam.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"

void RaceImaginePowerup::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RaceImaginePowerup::OnFireEventServerSide>();
}

void RaceImaginePowerup::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (sender->IsPlayer() && args == "powerup") {
		auto* possessorComponent = sender->GetComponent<PossessorComponent>();

		if (possessorComponent == nullptr) {
			return;
		}

		auto* vehicle = Game::entityManager->GetEntity(possessorComponent->GetPossessable());

		if (vehicle == nullptr) {
			return;
		}

		auto* destroyableComponent = vehicle->GetComponent<DestroyableComponent>();

		if (destroyableComponent == nullptr) {
			return;
		}

		destroyableComponent->Imagine(10);

		auto* missionComponent = sender->GetComponent<MissionComponent>();

		if (missionComponent == nullptr) return;
		missionComponent->Progress(eMissionTaskType::RACING, self->GetLOT(), static_cast<LWOOBJID>(eRacingTaskParam::COLLECT_IMAGINATION));
	}
}
