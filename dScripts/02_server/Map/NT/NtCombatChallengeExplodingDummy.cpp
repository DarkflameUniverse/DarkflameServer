#include "NtCombatChallengeExplodingDummy.h"
#include "CombatMessages.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "SkillComponent.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"

void NtCombatChallengeExplodingDummy::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtCombatChallengeExplodingDummy::OnDie>();
	registrar.Register<&NtCombatChallengeExplodingDummy::OnHitOrHealResult>();
}

void NtCombatChallengeExplodingDummy::OnDie(Entity* self, GameMessages::DieEvent& event) {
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

void NtCombatChallengeExplodingDummy::OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	[[maybe_unused]] int32_t damage = msg.damage;
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	auto numTimesHit = self->GetVar<int32_t>(u"numTimesHit");
	if (destroyableComponent && numTimesHit == 0) {
		self->SetVar<int32_t>(u"numTimesHit", 1);
		destroyableComponent->SetHealth(destroyableComponent->GetHealth() / 2);
		return;
	} else if (numTimesHit == 2) {
		return;
	}
	self->SetVar<int32_t>(u"numTimesHit", 2);

	const auto challengeObjectID = self->GetVar<LWOOBJID>(u"challengeObjectID");

	auto* challengeObject = Game::entityManager->GetEntity(challengeObjectID);

	if (challengeObject != nullptr) {
		GameMessages::HitOrHealResult result;
		result.attacker = attacker;
		result.damage = damage;
		challengeObject->HandleMsg(result);
	}
	auto skillComponent = self->GetComponent<SkillComponent>();
	if (skillComponent != nullptr) {
		skillComponent->CalculateBehavior(1338, 30875, attacker->GetObjectID());
	}
	GameMessages::PlayEmbeddedEffectOnAllClientsNearObject embeddedEffect;
	embeddedEffect.target = self->GetObjectID();
	embeddedEffect.effectName = u"camshake";
	embeddedEffect.fromObjectID = self->GetObjectID();
	embeddedEffect.radius = 16.0f;
	embeddedEffect.Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->Smash(attacker->GetObjectID());
}
