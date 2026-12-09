#include "FvBounceOverWall.h"
#include "MissionComponent.h"

void FvBounceOverWall::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvBounceOverWall::OnCollisionPhantom>();
}

void FvBounceOverWall::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	auto missionComponent = target->GetComponent<MissionComponent>();
	if (missionComponent == nullptr) return;

	// We force progress here to the Gate Crasher mission due to an overlap in LOTs with the 'Shark Bite' missions.
	missionComponent->ForceProgress(GateCrasherMissionId, GateCrasherMissionUid, 1);
}
