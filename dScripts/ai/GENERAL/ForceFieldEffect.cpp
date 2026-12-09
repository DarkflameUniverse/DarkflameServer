#include "ForceFieldEffect.h"

#include "Entity.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void ForceFieldEffect::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ForceFieldEffect::OnCollisionPhantom>();
}

void ForceFieldEffect::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target) return;

	GameMessages::PlayFXEffect(target->GetObjectID(), 3671, u"cast", "").Send(UNASSIGNED_SYSTEM_ADDRESS);
}
