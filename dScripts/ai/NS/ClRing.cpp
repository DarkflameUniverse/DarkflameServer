#include "ClRing.h"

void ClRing::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ClRing::OnCollisionPhantom>();
}

void ClRing::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	self->Smash(target->GetObjectID());
}
