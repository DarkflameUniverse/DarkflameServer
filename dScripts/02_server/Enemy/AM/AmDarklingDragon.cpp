#include "AmDarklingDragon.h"
#include "GeneralUtils.h"
#include "BaseCombatAIComponent.h"
#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "SkillComponent.h"
#include "BaseCombatAIComponent.h"
#include "EntityInfo.h"
#include "eAnimationFlags.h"
#include "RenderComponent.h"

void AmDarklingDragon::OnStartup(Entity* self) {
	self->SetVar<int32_t>(u"weakspot", 0);

	auto* baseCombatAIComponent = self->GetComponent<BaseCombatAIComponent>();

	if (baseCombatAIComponent != nullptr) {
		baseCombatAIComponent->SetStunImmune(true);
	}
}

void AmDarklingDragon::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmDarklingDragon::OnDie>();
	registrar.Register<&AmDarklingDragon::OnHitOrHealResult>();
	registrar.Register<&AmDarklingDragon::OnTimerDone>();
	registrar.Register<&AmDarklingDragon::OnFireEventServerSide>();
}

void AmDarklingDragon::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	if (self->GetVar<bool>(u"bDied")) {
		return;
	}

	self->SetVar<bool>(u"bDied", true);

	auto golemId = self->GetVar<LWOOBJID>(u"Golem");

	auto* golem = Game::entityManager->GetEntity(golemId);

	if (golem != nullptr) {
		golem->Smash(self->GetObjectID());
	}
}

void AmDarklingDragon::OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	[[maybe_unused]] int32_t damage = msg.damage;
	GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"gothit", "").Send(UNASSIGNED_SYSTEM_ADDRESS);

	if (true) {
		auto weakpoint = self->GetVar<int32_t>(u"weakspot");

		if (weakpoint == 1) {
			self->Smash(attacker->GetObjectID());
		}
	}

	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();

	if (destroyableComponent != nullptr) {
		if (destroyableComponent->GetArmor() > 0) return;

		auto weakpoint = self->GetVar<int32_t>(u"weakpoint");

		if (weakpoint == 0) {
			self->AddTimer("ReviveTimer", 12);

			auto* baseCombatAIComponent = self->GetComponent<BaseCombatAIComponent>();
			auto* skillComponent = self->GetComponent<SkillComponent>();

			if (baseCombatAIComponent != nullptr) {
				baseCombatAIComponent->SetDisabled(true);
				baseCombatAIComponent->SetStunned(true);
			}

			if (skillComponent != nullptr) {
				skillComponent->Interrupt();
				skillComponent->Reset();
			}

			self->SetVar<int32_t>(u"weakpoint", 2);
			GameMessages::ChangeIdleFlags idleFlags;
			idleFlags.target = self->GetObjectID();
			idleFlags.flagsOn = eAnimationFlags::IDLE_NONE;
			idleFlags.flagsOff = eAnimationFlags::IDLE_COMBAT;
			idleFlags.Send(UNASSIGNED_SYSTEM_ADDRESS);
			float animationTime = RenderComponent::PlayAnimation(self, u"stunstart", 1.7f);

			self->AddTimer("timeToStunLoop", 1.0f);

			auto position = self->GetPosition();
			auto forward = QuatUtils::Forward(self->GetRotation());
			auto backwards = forward * -1;

			forward.x *= 10;
			forward.z *= 10;

			auto rotation = self->GetRotation();

			auto objectPosition = NiPoint3();

			objectPosition.y = position.y;
			objectPosition.x = position.x - (backwards.x * 8);
			objectPosition.z = position.z - (backwards.z * 8);

			auto golem = self->GetVar<int32_t>(u"DragonSmashingGolem");

			EntityInfo info{};
			info.lot = golem != 0 ? golem : 8340;
			info.pos = objectPosition;
			info.rot = rotation;
			info.spawnerID = self->GetObjectID();
			info.settings.Insert<std::string>(u"rebuild_activators",
						std::to_string(objectPosition.x + forward.x) + "\x1f" +
						std::to_string(objectPosition.y) + "\x1f" +
						std::to_string(objectPosition.z + forward.z));
			info.settings.Insert<int32_t>(u"respawn", 100000);
			info.settings.Insert<float>(u"rebuild_reset_time", 15);
			info.settings.Insert<bool>(u"no_timed_spawn", true);
			info.settings.Insert<LWOOBJID>(u"Dragon", self->GetObjectID());

			auto* golemObject = Game::entityManager->CreateEntity(info);

			Game::entityManager->ConstructEntity(golemObject);
		}
	}
}

void AmDarklingDragon::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "ReviveHeldTimer") {
		self->AddTimer("backToAttack", 2.5);
	} else if (timerName == "ExposeWeakSpotTimer") {
		self->SetVar<int32_t>(u"weakspot", 1);
	} else if (timerName == "timeToStunLoop") {
		RenderComponent::PlayAnimation(self, u"stunloop", 1.8f);
	} else if (timerName == "ReviveTimer") {
		RenderComponent::PlayAnimation(self, u"stunend", 2.0f);
		self->AddTimer("backToAttack", 1);
	} else if (timerName == "backToAttack") {
		auto* baseCombatAIComponent = self->GetComponent<BaseCombatAIComponent>();
		auto* skillComponent = self->GetComponent<SkillComponent>();
		if (baseCombatAIComponent != nullptr) {
			baseCombatAIComponent->SetDisabled(false);
			baseCombatAIComponent->SetStunned(false);
		}
		if (skillComponent != nullptr) {
			skillComponent->Interrupt();
			skillComponent->Reset();
		}
		GameMessages::ChangeIdleFlags idleFlags;
		idleFlags.target = self->GetObjectID();
		idleFlags.flagsOn = eAnimationFlags::IDLE_COMBAT;
		idleFlags.flagsOff = eAnimationFlags::IDLE_NONE;
		idleFlags.Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->SetVar<int32_t>(u"weakspot", -1);
		GameMessages::NotifyObject(self->GetObjectID(), self->GetObjectID(), u"DragonRevive").Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void AmDarklingDragon::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args != "rebuildDone") return;

	self->AddTimer("ExposeWeakSpotTimer", 3.8f);

	self->CancelTimer("ReviveTimer");

	self->AddTimer("ReviveHeldTimer", 10.5f);

	self->SetVar<LWOOBJID>(u"Golem", sender->GetObjectID());

	RenderComponent::PlayAnimation(self, u"quickbuildhold", 1.9f);
}
