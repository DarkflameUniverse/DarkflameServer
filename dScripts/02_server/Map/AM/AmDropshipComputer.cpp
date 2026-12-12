#include "AmDropshipComputer.h"
#include "GeneralUtils.h"
#include "MissionComponent.h"
#include "QuickBuildComponent.h"
#include "InventoryComponent.h"
#include "dZoneManager.h"
#include "eMissionState.h"
#include "SpawnerMessages.h"

void AmDropshipComputer::OnStartup(Entity* self) {
	self->AddTimer("reset", 45.0f);
}

void AmDropshipComputer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmDropshipComputer::OnUse>();
	registrar.Register<&AmDropshipComputer::OnDie>();
	registrar.Register<&AmDropshipComputer::OnTimerDone>();
}

void AmDropshipComputer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

	if (!quickBuildComponent || quickBuildComponent->GetState() != eQuickBuildState::COMPLETED) return;

	auto* missionComponent = user->GetComponent<MissionComponent>();
	auto* inventoryComponent = user->GetComponent<InventoryComponent>();

	if (!missionComponent || !inventoryComponent) return;

	// Only players on the mission get the data card, and only once.
	if (missionComponent->GetMissionState(979) != eMissionState::ACTIVE || inventoryComponent->GetLotCount(m_NexusTalonDataCard) != 0) {
		return;
	}

	inventoryComponent->AddItem(m_NexusTalonDataCard, 1, eLootSourceType::NONE);
}

void AmDropshipComputer::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	// Reset this computer's spawner network and start the first one again, however it died.
	const auto myGroup = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"spawner_name"));
	const auto pipeGroup = myGroup.substr(0, 10);

	const auto samePipeSpawners = Game::zoneManager->GetSpawnersByName(myGroup);

	if (!samePipeSpawners.empty()) {
		samePipeSpawners[0]->SoftReset();

		samePipeSpawners[0]->Deactivate();
	}

	const auto firstPipeSpawners = Game::zoneManager->GetSpawnerIDsByName(pipeGroup + "1");

	if (!firstPipeSpawners.empty()) {
		GameMessages::SpawnerActivate().Send(firstPipeSpawners[0]);
	}
}

void AmDropshipComputer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	const auto* const quickBuildComponent = self->GetComponent<QuickBuildComponent>();

	if (!quickBuildComponent) return;

	if (timerName == "reset" && quickBuildComponent->GetState() == eQuickBuildState::OPEN) {
		self->Smash(self->GetObjectID(), eKillType::SILENT);
	}
}
