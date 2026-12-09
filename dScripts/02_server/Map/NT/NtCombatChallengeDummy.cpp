#include "NtCombatChallengeDummy.h"
#include "CombatMessages.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "Entity.h"

void NtCombatChallengeDummy::OnDie(Entity* self, Entity* killer) {
	const auto challengeObjectID = self->GetVar<LWOOBJID>(u"challengeObjectID");

	auto* challengeObject = Game::entityManager->GetEntity(challengeObjectID);

	if (challengeObject != nullptr) {
		// The challenge's script hears of the death (a server send naming the killer)
		GameMessages::NetGameMsgEvent<GameMessages::Die> die;
		die.msg.killerID = killer ? killer->GetObjectID() : LWOOBJID_EMPTY;
		die.sender = killer;
		challengeObject->HandleMsg(die);
	}
}

void NtCombatChallengeDummy::OnHitOrHealResult(Entity* self, Entity* attacker, int32_t damage) {
	const auto challengeObjectID = self->GetVar<LWOOBJID>(u"challengeObjectID");

	auto* challengeObject = Game::entityManager->GetEntity(challengeObjectID);

	if (challengeObject != nullptr) {
		GameMessages::HitOrHealResult result;
		result.attacker = attacker;
		result.damage = damage;
		challengeObject->HandleMsg(result);
	}
}
