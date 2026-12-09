#include "SkillEventBehavior.h"
#include "ScriptMessages.h"
#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "EntityManager.h"
#include "CppScripts.h"
#include "Entity.h"

void SkillEventBehavior::Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) {
	auto* target = Game::entityManager->GetEntity(branch.target);
	auto* caster = Game::entityManager->GetEntity(context->originator);

	if (caster != nullptr && target != nullptr && !this->m_effectHandle.empty()) {
		GameMessages::SkillEventFired fired;
		fired.caster = caster;
		fired.message = this->m_effectHandle;
		target->HandleMsg(fired);
	}
}

void SkillEventBehavior::Calculate(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) {
	auto* target = Game::entityManager->GetEntity(branch.target);
	auto* caster = Game::entityManager->GetEntity(context->originator);

	if (caster != nullptr && target != nullptr && !this->m_effectHandle.empty()) {
		GameMessages::SkillEventFired fired;
		fired.caster = caster;
		fired.message = this->m_effectHandle;
		target->HandleMsg(fired);
	}
}
