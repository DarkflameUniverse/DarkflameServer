#include "NtXRayServer.h"
#include "SkillComponent.h"

void NtXRayServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtXRayServer::OnCollisionPhantom>();
}

void NtXRayServer::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	auto* skillComponent = target->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	skillComponent->CalculateBehavior(1220, 27641, target->GetObjectID());
}
