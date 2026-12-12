#include "FvFacilityBrick.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "dZoneManager.h"
#include "EntityManager.h"
#include "SpawnerMessages.h"

void FvFacilityBrick::OnStartup(Entity* self) {
	self->SetVar(u"ConsoleLEFTActive", false);
	self->SetVar(u"ConsoleRIGHTtActive", false);
}

void FvFacilityBrick::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvFacilityBrick::OnNotifyObject>();
	registrar.Register<&FvFacilityBrick::OnFireEventServerSide>();
}

void FvFacilityBrick::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	const auto brickObjs = Game::zoneManager->GetSpawnerIDsByName("ImaginationBrick");
	const auto brickSpawner = brickObjs.empty() ? LWOOBJID_EMPTY : brickObjs[0];
	const auto bugObjs = Game::zoneManager->GetSpawnerIDsByName("MaelstromBug");
	const auto bugSpawner = bugObjs.empty() ? LWOOBJID_EMPTY : bugObjs[0];
	const auto canisterObjs = Game::zoneManager->GetSpawnerIDsByName("BrickCanister");
	const auto canisterSpawner = canisterObjs.empty() ? LWOOBJID_EMPTY : canisterObjs[0];

	if (name == "ConsoleLeftUp") {
		GameMessages::StopFXEffect(self->GetObjectID(), true, "LeftPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2775, u"create", "LeftPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (name == "ConsoleLeftDown") {
		self->SetVar(u"ConsoleLEFTActive", false);

		GameMessages::StopFXEffect(self->GetObjectID(), true, "LeftPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::StopFXEffect(self->GetObjectID(), true, "LeftPipeOn").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2774, u"create", "LeftPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (name == "ConsoleLeftActive") {
		self->SetVar(u"ConsoleLEFTActive", true);

		GameMessages::StopFXEffect(self->GetObjectID(), true, "LeftPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2776, u"create", "LeftPipeOn").Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	else if (name == "ConsoleRightUp") {
		GameMessages::StopFXEffect(self->GetObjectID(), true, "RightPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2778, u"create", "RightPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (name == "ConsoleRightDown") {
		self->SetVar(u"ConsoleRIGHTActive", false);

		GameMessages::StopFXEffect(self->GetObjectID(), true, "RightPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::StopFXEffect(self->GetObjectID(), true, "RightPipeOn").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2777, u"create", "RightPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (name == "ConsoleRightActive") {
		self->SetVar(u"ConsoleRIGHTActive", true);

		GameMessages::StopFXEffect(self->GetObjectID(), true, "RightPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::PlayFXEffect(self->GetObjectID(), 2779, u"create", "RightPipeEnergy").Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	if (self->GetVar<bool>(u"ConsoleLEFTActive") && self->GetVar<bool>(u"ConsoleRIGHTActive")) {
		auto* object = Game::entityManager->GetEntitiesInGroup("Brick")[0];

		if (object != nullptr) {
			GameMessages::PlayFXEffect(object->GetObjectID(), 122, u"create", "bluebrick").Send(UNASSIGNED_SYSTEM_ADDRESS);
			GameMessages::PlayFXEffect(object->GetObjectID(), 1034, u"cast", "imaginationexplosion").Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		object = Game::entityManager->GetEntitiesInGroup("Canister")[0];

		if (object != nullptr) {
			object->Smash(self->GetObjectID(), eKillType::SILENT);
		}

		GameMessages::SpawnerReset().Send(canisterSpawner);
		GameMessages::SpawnerDeactivate().Send(canisterSpawner);
	} else if (self->GetVar<bool>(u"ConsoleLEFTActive") || self->GetVar<bool>(u"ConsoleRIGHTActive")) {
		if (brickSpawner != LWOOBJID_EMPTY) GameMessages::SpawnerActivate().Send(brickSpawner);

		auto* object = Game::entityManager->GetEntitiesInGroup("Brick")[0];

		if (object != nullptr) {
			GameMessages::StopFXEffect(object->GetObjectID(), true, "bluebrick").Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		if (bugSpawner != LWOOBJID_EMPTY) {
			GameMessages::SpawnerReset().Send(bugSpawner);
			GameMessages::SpawnerDeactivate().Send(bugSpawner);
		}

		if (canisterSpawner != LWOOBJID_EMPTY) {
			GameMessages::SpawnerReset().Send(canisterSpawner);
			GameMessages::SpawnerActivate().Send(canisterSpawner);
		}
	} else {
		if (brickSpawner != LWOOBJID_EMPTY) {
			GameMessages::SpawnerReset().Send(brickSpawner);
			GameMessages::SpawnerDeactivate().Send(brickSpawner);
		}

		if (bugSpawner != LWOOBJID_EMPTY) {
			GameMessages::SpawnerReset().Send(bugSpawner);
			GameMessages::SpawnerActivate().Send(bugSpawner);
		}
	}
}

void FvFacilityBrick::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args != "PlayFX") {
		return;
	}

	GameMessages::PlayFXEffect(self->GetObjectID(), 2774, u"create", "LeftPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect(self->GetObjectID(), 2777, u"create", "RightPipeOff").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect(self->GetObjectID(), 2750, u"create", "imagination_canister").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect(self->GetObjectID(), 2751, u"create", "canister_light_filler").Send(UNASSIGNED_SYSTEM_ADDRESS);
}
