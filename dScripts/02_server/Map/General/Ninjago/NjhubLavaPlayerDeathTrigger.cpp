#include "NjhubLavaPlayerDeathTrigger.h"
#include "Entity.h"
#include "DestroyableComponent.h"

// Whatever falls in dies (RequestDie does nothing to an object that cannot die); the player faction (1) drowns
void NjhubLavaPlayerDeathTrigger::OnCollisionPhantom(Entity* self, Entity* target) {
	if (!target) return;
	auto* const destroyable = target->GetComponent<DestroyableComponent>();
	if (!destroyable) return;
	target->Smash(self->GetObjectID(), eKillType::VIOLENT, destroyable->HasFaction(1) ? u"drown" : u"");
}
