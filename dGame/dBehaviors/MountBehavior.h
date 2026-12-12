#pragma once
#include "Behavior.h"

// Mount (template 64): the client casts it without writing anything (its Cast does nothing), so it is the server's.
// With mount 0 (the skill sets' dismount skill, 1648) the caster's rider gets off it: the skill is cast by the
// possessed object for its possessor, or by a player for what they possess. Other values are in no data.
class MountBehavior final : public Behavior {
public:
	explicit MountBehavior(const uint32_t behaviorId) : Behavior(behaviorId) {}

	void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override;
	void Calculate(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override;
	void Load() override;

	bool GetMount() const { return m_Mount; }

private:
	bool m_Mount{};
};
