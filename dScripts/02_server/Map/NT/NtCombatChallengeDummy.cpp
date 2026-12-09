#include "NtCombatChallengeDummy.h"
#include "CombatMessages.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "Entity.h"

void NtCombatChallengeDummy::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtCombatChallengeDummy::OnDie>();
	registrar.Register<&NtCombatChallengeDummy::OnHitOrHealResult>();
}

void NtCombatChallengeDummy::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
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

void NtCombatChallengeDummy::OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	[[maybe_unused]] int32_t damage = msg.damage;
	const auto challengeObjectID = self->GetVar<LWOOBJID>(u"challengeObjectID");

	auto* challengeObject = Game::entityManager->GetEntity(challengeObjectID);

	if (challengeObject != nullptr) {
		GameMessages::HitOrHealResult result;
		result.attacker = attacker;
		result.damage = damage;
		challengeObject->HandleMsg(result);
	}
}
