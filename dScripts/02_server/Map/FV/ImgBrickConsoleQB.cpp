#include "ImgBrickConsoleQB.h"
#include "GeneralUtils.h"
#include "QuickBuildComponent.h"
#include "dZoneManager.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "InventoryComponent.h"
#include "eTerminateType.h"
#include "SpawnerMessages.h"

int32_t ImgBrickConsoleQB::ResetBricks = 30;
int32_t ImgBrickConsoleQB::ResetConsole = 60;
int32_t ImgBrickConsoleQB::ResetInteract = 45;

void ImgBrickConsoleQB::OnStartup(Entity* self) {
	self->SetNetworkVar(u"used", false);

	self->AddTimer("reset", ResetBricks);
}

void ImgBrickConsoleQB::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ImgBrickConsoleQB::OnUse>();
	registrar.Register<&ImgBrickConsoleQB::OnDie>();
	registrar.Register<&ImgBrickConsoleQB::OnTimerDone>();
}

void ImgBrickConsoleQB::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

	if (quickBuildComponent->GetState() == eQuickBuildState::COMPLETED) {
		if (!self->GetNetworkVar<bool>(u"used")) {
			const auto consoles = Game::entityManager->GetEntitiesInGroup("Console");

			auto bothBuilt = false;

			for (auto* console : consoles) {
				auto* consoleQuickBuildComponent = console->GetComponent<QuickBuildComponent>();

				if (consoleQuickBuildComponent->GetState() != eQuickBuildState::COMPLETED) {
					continue;
				}

				console->CancelAllTimers();

				if (console->GetNetworkVar<bool>(u"used")) {
					bothBuilt = true;
				}
			}

			if (bothBuilt) {
				SmashCanister(self);
			} else {
				SpawnBrick(self);
			}

			self->AddTimer("Die", ResetInteract);

			auto onFX = 0;

			const auto location = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"console"));

			if (location == "Left") {
				onFX = 2776;
			} else {
				onFX = 2779;
			}

			const auto& facility = Game::entityManager->GetEntitiesInGroup("FacilityPipes");

			if (!facility.empty()) {
				GameMessages::StopFXEffect(facility[0]->GetObjectID(), true, location + "PipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
				GameMessages::PlayFXEffect(facility[0]->GetObjectID(), onFX, u"create", location + "PipeOn").Send(UNASSIGNED_SYSTEM_ADDRESS);
			}
		}

		auto* player = user;

		auto* missionComponent = player->GetComponent<MissionComponent>();
		auto* inventoryComponent = player->GetComponent<InventoryComponent>();

		if (missionComponent != nullptr && inventoryComponent != nullptr) {
			if (missionComponent->GetMissionState(1302) == eMissionState::ACTIVE) {
				inventoryComponent->RemoveItem(13074, 1, eInventoryType::ALL);

				missionComponent->ForceProgressTaskType(1302, 1, 1);
			}

			if (missionComponent->GetMissionState(1926) == eMissionState::ACTIVE) {
				inventoryComponent->RemoveItem(14472, 1, eInventoryType::ALL);

				missionComponent->ForceProgressTaskType(1926, 1, 1);
			}
		}

		self->SetNetworkVar(u"used", true);

		GameMessages::TerminateInteraction(player->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void ImgBrickConsoleQB::SpawnBrick(Entity* self) {
	const auto netDevil = Game::zoneManager->GetSpawnerIDsByName("MaelstromBug");
	if (!netDevil.empty()) {
		GameMessages::SpawnerReset().Send(netDevil[0]);
		GameMessages::SpawnerDeactivate().Send(netDevil[0]);
	}

	const auto brick = Game::zoneManager->GetSpawnerIDsByName("Imagination");
	if (!brick.empty()) {
		GameMessages::SpawnerActivate().Send(brick[0]);
	}
}

void ImgBrickConsoleQB::SmashCanister(Entity* self) {
	const auto brick = Game::entityManager->GetEntitiesInGroup("Imagination");
	if (!brick.empty()) {
		GameMessages::PlayFXEffect(brick[0]->GetObjectID(), 122, u"create", "bluebrick").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(brick[0]->GetObjectID(), 1034, u"cast", "imaginationexplosion").Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	const auto canisters = Game::entityManager->GetEntitiesInGroup("Canister");
	for (auto* canister : canisters) {
		canister->Smash(canister->GetObjectID(), eKillType::VIOLENT);
	}

	const auto canister = Game::zoneManager->GetSpawnerIDsByName("BrickCanister");
	if (!canister.empty()) {
		GameMessages::SpawnerReset().Send(canister[0]);
		GameMessages::SpawnerDeactivate().Send(canister[0]);
	}
}

void ImgBrickConsoleQB::OnQuickBuildComplete(Entity* self, Entity* target) {
	auto energyFX = 0;

	const auto location = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"console"));

	if (location == "Left") {
		energyFX = 2775;
	} else {
		energyFX = 2778;
	}

	const auto& facility = Game::entityManager->GetEntitiesInGroup("FacilityPipes");

	if (!facility.empty()) {
		GameMessages::StopFXEffect(facility[0]->GetObjectID(), true, location + "PipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(facility[0]->GetObjectID(), energyFX, u"create", location + "PipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	const auto consoles = Game::entityManager->GetEntitiesInGroup("Console");

	for (auto* console : consoles) {
		auto* consoleQuickBuildComponent = console->GetComponent<QuickBuildComponent>();

		if (consoleQuickBuildComponent->GetState() != eQuickBuildState::COMPLETED) {
			continue;
		}

		console->CancelAllTimers();
	}

	self->AddTimer("Die", ResetConsole);
}

void ImgBrickConsoleQB::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	if (self->GetVar<bool>(u"Died")) {
		return;
	}

	self->CancelAllTimers();

	self->SetVar(u"Died", true);

	auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

	if (quickBuildComponent->GetState() == eQuickBuildState::COMPLETED) {
		auto offFX = 0;

		const auto location = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"console"));

		if (location == "Left") {
			offFX = 2774;
		} else {
			offFX = 2777;
		}

		const auto& facility = Game::entityManager->GetEntitiesInGroup("FacilityPipes");

		if (!facility.empty()) {
			GameMessages::StopFXEffect(facility[0]->GetObjectID(), true, location + "PipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
			GameMessages::StopFXEffect(facility[0]->GetObjectID(), true, location + "PipeOn").Send(UNASSIGNED_SYSTEM_ADDRESS);
			GameMessages::PlayFXEffect(facility[0]->GetObjectID(), offFX, u"create", location + "PipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
			GameMessages::PlayFXEffect(facility[0]->GetObjectID(), 2750, u"create", location + "imagination_canister").Send(UNASSIGNED_SYSTEM_ADDRESS);
		}
	}

	const auto myGroup = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"spawner_name"));

	const auto pipeGroup = myGroup.substr(0, 10);

	const auto firstPipe = pipeGroup + "1";

	const auto samePipeSpawner = Game::zoneManager->GetSpawnerIDsByName(myGroup);
	if (!samePipeSpawner.empty()) {
		GameMessages::SpawnerReset().Send(samePipeSpawner[0]);
		GameMessages::SpawnerDeactivate().Send(samePipeSpawner[0]);
	}

	const auto firstPipeSpawner = Game::zoneManager->GetSpawnerIDsByName(firstPipe);
	if (!firstPipeSpawner.empty()) {
		GameMessages::SpawnerActivate().Send(firstPipeSpawner[0]);
	}

	const auto netdevil = Game::zoneManager->GetSpawnerIDsByName("Imagination");
	if (!netdevil.empty()) {
		GameMessages::SpawnerReset().Send(netdevil[0]);
		GameMessages::SpawnerDeactivate().Send(netdevil[0]);
	}

	const auto brick = Game::zoneManager->GetSpawnerIDsByName("MaelstromBug");
	if (!brick.empty()) {
		GameMessages::SpawnerActivate().Send(brick[0]);
	}

	const auto canister = Game::zoneManager->GetSpawnerIDsByName("BrickCanister");
	if (!canister.empty()) {
		GameMessages::SpawnerActivate().Send(canister[0]);
	}

	self->SetNetworkVar(u"used", false);
}

void ImgBrickConsoleQB::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "reset") {
		auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

		if (quickBuildComponent->GetState() == eQuickBuildState::OPEN) {
			self->Smash(self->GetObjectID(), eKillType::SILENT);
		}
	} else if (timerName == "Die") {
		const auto consoles = Game::entityManager->GetEntitiesInGroup("Console");

		for (auto* console : consoles) {
			console->Smash(console->GetObjectID(), eKillType::VIOLENT);
		}
	}
}
