#include "WildMedusaData.h"

#include "Entity.h"
#include "BaseCombatAIComponent.h"
#include "MovementAIComponent.h"

const MedusaSnakes::Part* MedusaSnakes::GetPart(const LOT lot) {
	for (const auto& part : PARTS) {
		if (part.lot == lot) return &part;
	}
	return nullptr;
}

void MedusaSnakes::LuaAi::Apply(Entity* self, const Settings& set) {
	auto* const combat = self->GetComponent<BaseCombatAIComponent>();
	if (combat) {
		// oStart: the aggroRadius proximity, for an Aggressive one only
		if (set.aggression == Aggression::Aggressive) combat->SetAggroRadius(set.aggroRadius);
		// aggro.onEnter: SetTetherPoint { radius = tetherRadius } and
		// FollowTarget { radius = AggroDist, speed = AggroSpeed * 2, keepFollowing = true }
		combat->SetHardTetherRadius(set.tetherRadius);
		combat->SetAttackRadius(set.aggroDist);
		combat->SetPursuitSpeed(PursuitSpeed(set));
		// tether.onEnter: GoTo { speed = tetherSpeed }
		combat->SetTetherSpeed(set.tetherSpeed);
	}

	// conductRadius: no conduct proximity is made, nothing reads it

	auto* const movement = self->GetComponent<MovementAIComponent>();
	if (movement) {
		// Meander: GoTo { speed = WanderSpeed } within wanderRadius, then a WanderDelayMin..Max pause. Only a
		// Wander one has the Meander state; a Guard one stays put
		movement->SetWanderRadius(set.wanderRadius);
		movement->SetWanderSpeed(set.wanderSpeed);
		movement->SetWanderDelay(set.wanderDelayMin, set.wanderDelayMax);
		movement->SetWanderChance(set.movementType == MovementType::Wander ? set.wanderChance : 0.0f);
	}
}
