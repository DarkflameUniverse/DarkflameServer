#include "ActPlayerDeathTrigger.h"

#include "Entity.h"

void ActPlayerDeathTrigger::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ActPlayerDeathTrigger::OnCollisionPhantom>();
}

void ActPlayerDeathTrigger::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target->IsPlayer() || target->GetIsDead() || !target->GetPlayerReadyForUpdates()) return; //Don't kill already dead players or players not ready

	target->Smash(self->GetObjectID(), eKillType::SILENT);
}
