#include "GrowingFlower.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "eMissionState.h"
#include "ScriptedActivityComponent.h"
#include "Loot.h"

void GrowingFlower::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GrowingFlower::OnSkillEventFired>();
	registrar.Register<&GrowingFlower::OnTimerDone>();
}

void GrowingFlower::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* target = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (!self->GetVar<bool>(u"blooming") && (message == "waterspray" || message == "shovelgrow")) {
		self->SetVar<bool>(u"blooming", true);
		self->SetNetworkVar(u"blooming", true);
		self->AddTimer("FlowerDie", GrowingFlower::aliveTime);

		const auto mission1 = self->GetVar<int32_t>(u"missionID");
		const auto mission2 = self->GetVar<int32_t>(u"missionID2");

		auto* scriptedActivityComponent = self->GetComponent<ScriptedActivityComponent>();
		if (scriptedActivityComponent != nullptr) {
			// No live samples of this drop: kept sourced from the flower
			Loot::DropActivityLoot(target, self->GetObjectID(), scriptedActivityComponent->GetActivityID(), 0, false);
		}

		auto* missionComponent = target->GetComponent<MissionComponent>();
		if (missionComponent != nullptr) {
			for (const auto mission : achievementIDs)
				missionComponent->ForceProgressTaskType(mission, static_cast<uint32_t>(eMissionTaskType::SCRIPT), 1);

			if (mission1 && missionComponent->GetMissionState(mission1) == eMissionState::ACTIVE)
				missionComponent->ForceProgressTaskType(mission1, static_cast<uint32_t>(eMissionTaskType::SCRIPT), 1);

			if (mission2 && missionComponent->GetMissionState(mission2) == eMissionState::ACTIVE)
				missionComponent->ForceProgressTaskType(mission2, static_cast<uint32_t>(eMissionTaskType::SCRIPT), 1);
		}
	}
}

void GrowingFlower::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string message = msg.name;
	if (message == "FlowerDie") {
		self->Smash();
	}
}

const std::vector<uint32_t> GrowingFlower::achievementIDs = { 143, 152, 153, 1409, 1507, 1544, 1581, 1845 };
