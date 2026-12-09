#include "AgShipPlayerDeathTrigger.h"
#include "Entity.h"

void AgShipPlayerDeathTrigger::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgShipPlayerDeathTrigger::OnCollisionPhantom>();
}

void AgShipPlayerDeathTrigger::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (target->GetLOT() == 1 && !target->GetIsDead()) {
		target->Smash(self->GetObjectID(), eKillType::VIOLENT, u"electro-shock-death");
	}
}
