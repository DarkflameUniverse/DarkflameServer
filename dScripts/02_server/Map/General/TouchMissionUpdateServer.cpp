#include "TouchMissionUpdateServer.h"

#include "Entity.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"

void TouchMissionUpdateServer::OnStartup(Entity* self) {
	self->SetProximityRadius(20, "touchCheck"); // Those does not have a collider for some reason?
}

void TouchMissionUpdateServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&TouchMissionUpdateServer::OnCollisionPhantom>();
	registrar.Register<&TouchMissionUpdateServer::OnProximityUpdate>();
}

void TouchMissionUpdateServer::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	int32_t missionId = self->GetVar<int32_t>(u"TouchCompleteID");

	if (missionId == 0) {
		return;
	}

	auto* missionComponent = static_cast<MissionComponent*>(target->GetComponent(eReplicaComponentType::MISSION));

	if (missionComponent == nullptr) {
		return;
	}

	auto* mission = missionComponent->GetMission(missionId);

	if (mission == nullptr) {
		return;
	}

	const auto state = mission->GetMissionState();

	if (state >= eMissionState::COMPLETE || mission->GetCompletions() > 1) {
		return;
	}

	for (auto* task : mission->GetTasks()) {
		if (!task->IsComplete()) {
			task->Complete();
		}
	}

	mission->CheckCompletion();
}

void TouchMissionUpdateServer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] const std::string name = msg.name;
	[[maybe_unused]] const std::string status = msg.status;
	if (name != "touchCheck" || status != "ENTER") {
		return;
	}

	GameMessages::CollisionPhantom phantom;
	phantom.other = entering;
	OnCollisionPhantom(self, phantom);
}
