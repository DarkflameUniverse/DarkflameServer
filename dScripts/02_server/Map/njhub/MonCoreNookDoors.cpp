#include "MonCoreNookDoors.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "SpawnerMessages.h"

void MonCoreNookDoors::OnStartup(Entity* self) {
	SpawnDoor(self);
}

void MonCoreNookDoors::SpawnDoor(Entity* self) {
	const auto doorNum = self->GetVarAsString(u"number");

	if (doorNum.empty()) {
		return;
	}

	const auto spawners = Game::zoneManager->GetSpawnerIDsByName("MonCoreNookDoor0" + doorNum);

	if (spawners.empty()) {
		return;
	}

	const auto spawner = spawners[0];

	GameMessages::SpawnerReset().Send(spawner);
	GameMessages::SpawnerActivate().Send(spawner);
}

void MonCoreNookDoors::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&MonCoreNookDoors::OnFireEventServerSide>();
	registrar.Register<&MonCoreNookDoors::OnTimerDone>();
}

void MonCoreNookDoors::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "DoorSmashed") {
		self->AddTimer("RespawnDoor", 30);
	}
}

void MonCoreNookDoors::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "RespawnDoor") {
		SpawnDoor(self);
	}
}
