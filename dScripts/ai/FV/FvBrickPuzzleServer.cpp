#include "FvBrickPuzzleServer.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "Spawner.h"
#include "QuickBuildComponent.h"
#include "SpawnerMessages.h"

void FvBrickPuzzleServer::OnStartup(Entity* self) {
	const auto myGroup = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"spawner_name"));
	if (myGroup.size() <= 10) return;

	const auto pipeNum = GeneralUtils::TryParse<int32_t>(myGroup.substr(10, 1));
	if (!pipeNum) return;

	if (pipeNum != 1) {
		self->AddTimer("reset", 30);
	}
}

void FvBrickPuzzleServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvBrickPuzzleServer::OnDie>();
	registrar.Register<&FvBrickPuzzleServer::OnTimerDone>();
}

void FvBrickPuzzleServer::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	const auto myGroup = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"spawner_name"));
	if (myGroup.size() <= 10) return;

	const auto pipeNum = GeneralUtils::TryParse<int32_t>(myGroup.substr(10, 1));
	if (!pipeNum) return;

	const auto pipeGroup = myGroup.substr(0, 10);

	const auto nextPipeNum = pipeNum.value() + 1;

	const auto samePipeSpawners = Game::zoneManager->GetSpawnersByName(myGroup);

	if (!samePipeSpawners.empty()) {
		samePipeSpawners[0]->SoftReset();

		samePipeSpawners[0]->Deactivate();
	}

	if (killer && killer->IsPlayer()) {
		const auto nextPipe = pipeGroup + std::to_string(nextPipeNum);

		const auto nextPipeSpawners = Game::zoneManager->GetSpawnerIDsByName(nextPipe);

		if (!nextPipeSpawners.empty()) {
			GameMessages::SpawnerActivate().Send(nextPipeSpawners[0]);
		}
	} else {
		const auto nextPipe = pipeGroup + "1";

		const auto firstPipeSpawners = Game::zoneManager->GetSpawnerIDsByName(nextPipe);

		if (!firstPipeSpawners.empty()) {
			GameMessages::SpawnerActivate().Send(firstPipeSpawners[0]);
		}
	}

}

void FvBrickPuzzleServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "reset") {
		auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

		if (quickBuildComponent != nullptr && quickBuildComponent->GetState() == eQuickBuildState::OPEN) {
			self->Smash(self->GetObjectID(), eKillType::SILENT);
		}
	}
}
