#include "KnockbackBehavior.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "Logger.h"
#include "NiQuaternion.h"

namespace {
	// Limits from KnockbackBehavior::Cast in the 1.10.64 client
	constexpr float g_MaxStrength = 300.0f;
	constexpr float g_StraightUpMinAngle = 89.0f;
	constexpr float g_StraightUpMaxAngle = 91.0f;

	[[nodiscard]] bool IsBlockingKnockbacks(const LWOOBJID id) {
		const auto* const entity = Game::entityManager->GetEntity(id);
		if (!entity) return false;

		const auto* const destroyableComponent = entity->GetComponent<DestroyableComponent>();
		return destroyableComponent && destroyableComponent->IsKnockbackImmune();
	}
}

void KnockbackBehavior::Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) {
	if (IgnoresSelf(*context, branch)) return;

	const auto participants = GetParticipants(*context, branch);

	// The blocked bit is only sent when the caster isn't the one knocked back
	if (participants.victim != context->caster) {
		bool blocked{};
		if (!bitStream.Read(blocked)) {
			LOG("Unable to read blocked from bitStream, aborting Handle! %i", bitStream.GetNumberOfUnreadBits());
			return;
		}

		if (blocked || IsBlockingKnockbacks(participants.victim)) return;
	}

	Apply(*context, branch, participants);
}

void KnockbackBehavior::Calculate(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) {
	if (IgnoresSelf(*context, branch)) return;

	const auto participants = GetParticipants(*context, branch);

	if (participants.victim != context->caster) {
		const bool blocked = IsBlockingKnockbacks(participants.victim);
		bitStream.Write(blocked);

		if (blocked) return;
	}

	Apply(*context, branch, participants);
}

void KnockbackBehavior::Load() {
	m_Strength = GetFloat("strength");
	m_Angle = GetFloat("angle");
	m_Relative = GetBoolean("relative");
	m_KnockbackCaster = GetBoolean("caster");
	m_IgnoreSelf = GetBoolean("ignore_self", true);
}

bool KnockbackBehavior::IgnoresSelf(const BehaviorContext& context, const BehaviorBranchContext& branch) const {
	return m_IgnoreSelf && context.caster == branch.target;
}

KnockbackBehavior::Participants KnockbackBehavior::GetParticipants(const BehaviorContext& context, const BehaviorBranchContext& branch) const {
	if (m_KnockbackCaster) return { .victim = context.caster, .source = branch.target };

	return { .victim = branch.target, .source = context.caster };
}

void KnockbackBehavior::Apply(const BehaviorContext& context, const BehaviorBranchContext& branch, const Participants& participants) const {
	// The client checks the target's immunity, even when the caster is the one knocked back
	const auto* const target = Game::entityManager->GetEntity(branch.target);
	auto* const targetDestroyable = target ? target->GetComponent<DestroyableComponent>() : nullptr;
	if (targetDestroyable && targetDestroyable->GetImmuneToKnockback()) return;

	const auto vector = CalculateVector(participants);
	if (!vector) return;

	// Players knock themselves back from the echoed skill, so this only moves server-controlled entities
	GameMessages::Knockback knockback{};
	knockback.caster = participants.source;
	knockback.originator = context.originator;
	knockback.vector = *vector;
	knockback.Send(participants.victim);
}

std::optional<NiPoint3> KnockbackBehavior::CalculateVector(const Participants& participants) const {
	const auto* const victim = Game::entityManager->GetEntity(participants.victim);
	if (!victim) return std::nullopt;

	NiPoint3 direction = NiPoint3Constant::UNIT_Y;
	if (m_Angle <= g_StraightUpMinAngle || m_Angle >= g_StraightUpMaxAngle) {
		if (m_Relative) {
			direction = QuatUtils::Forward(victim->GetRotation()) * -1.0f;
		} else {
			const auto* const source = Game::entityManager->GetEntity(participants.source);
			if (!source) return std::nullopt;

			direction = victim->GetPosition() - source->GetPosition();
		}

		direction.y = 0.0f;
		direction = direction.Unitize();
		direction.y += std::tan(m_Angle * std::numbers::pi_v<float> / 180.0f);
		direction = direction.Unitize();
	}

	return direction * std::min(m_Strength, g_MaxStrength);
}
