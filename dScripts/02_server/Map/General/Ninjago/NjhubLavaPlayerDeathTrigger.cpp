#include "NjhubLavaPlayerDeathTrigger.h"
#include "Entity.h"
#include "DestroyableComponent.h"

// Whatever falls in dies (RequestDie does nothing to an object that cannot die); the player faction (1) drowns
void NjhubLavaPlayerDeathTrigger::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjhubLavaPlayerDeathTrigger::OnCollisionPhantom>();
}

void NjhubLavaPlayerDeathTrigger::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target) return;
	auto* const destroyable = target->GetComponent<DestroyableComponent>();
	if (!destroyable) return;
	target->Smash(self->GetObjectID(), eKillType::VIOLENT, destroyable->HasFaction(1) ? u"drown" : u"");
}
