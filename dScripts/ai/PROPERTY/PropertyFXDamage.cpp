#include "PropertyFXDamage.h"
#include "DestroyableComponent.h"
#include "SkillComponent.h"

void PropertyFXDamage::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PropertyFXDamage::OnCollisionPhantom>();
}

void PropertyFXDamage::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (target == nullptr)
		return;

	auto* skills = self->GetComponent<SkillComponent>();
	auto* targetStats = target->GetComponent<DestroyableComponent>();

	if (skills != nullptr && targetStats != nullptr) {
		auto targetFactions = targetStats->GetFactionIDs();
		if (std::find(targetFactions.begin(), targetFactions.end(), 1) != targetFactions.end()) {
			skills->CalculateBehavior(692, 11386, target->GetObjectID());
		}
	}
}
