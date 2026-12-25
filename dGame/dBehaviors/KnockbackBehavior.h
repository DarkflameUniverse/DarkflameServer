#pragma once

#include <optional>

#include "Behavior.h"
#include "NiPoint3.h"

class KnockbackBehavior final : public Behavior {
public:
	explicit KnockbackBehavior(const uint32_t behaviorID) : Behavior(behaviorID) {}

	void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override;

	void Calculate(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override;

	void Load() override;

private:
	// Who is knocked back, and who they are knocked away from
	struct Participants {
		LWOOBJID victim{ LWOOBJID_EMPTY };
		LWOOBJID source{ LWOOBJID_EMPTY };
	};

	[[nodiscard]] bool IgnoresSelf(const BehaviorContext& context, const BehaviorBranchContext& branch) const;

	[[nodiscard]] Participants GetParticipants(const BehaviorContext& context, const BehaviorBranchContext& branch) const;

	/**
	 * Knocks the victim back unless the target is immune to knockbacks
	 */
	void Apply(const BehaviorContext& context, const BehaviorBranchContext& branch, const Participants& participants) const;

	/**
	 * @return The knockback velocity, or nullopt if either entity is missing
	 */
	[[nodiscard]] std::optional<NiPoint3> CalculateVector(const Participants& participants) const;

	float m_Strength{};

	// Launch angle above the horizontal, in degrees
	float m_Angle{};

	// Knock the victim backwards from where it faces, instead of away from the source
	bool m_Relative{};

	// Knock back the caster instead of the target
	bool m_KnockbackCaster{};

	// Do nothing when the caster targets itself
	bool m_IgnoreSelf{};
};
