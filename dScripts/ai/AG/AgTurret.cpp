#include "AgTurret.h"

#include "Entity.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MovementMessages.h"
#include "BaseCombatAIComponent.h"
#include "ControllablePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "GeneralUtils.h"
#include "eQuickBuildState.h"
#include "eStateChangeType.h"

namespace {
	void EnableCombatAI(Entity* self, const bool enable) {
		auto* const combat = self->GetComponent<BaseCombatAIComponent>();
		if (combat) combat->SetDisabled(!enable);
	}

	// GAMEOBJ:GetTimer():AddTimerWithCancel
	void AddTickTimer(Entity* self) {
		self->CancelTimer("TickTime");
		self->AddTimer("TickTime", AgTurret::TICK_TIME);
	}
};

const LuaAI::Settings& AgTurret::Settings(const bool forShip) {
	static const auto make = [](const bool ship) {
		LuaAI::Settings set{};
		set.suspendLuaAI = true;
		set.suspendLuaMovementAI = ship;
		set.aggroRadius = 30.0f;
		set.tetherRadius = 30.0f;
		set.tetherSpeed = 8.0f;
		set.wanderRadius = 0;
		set.aggression = LuaAI::Aggression::Aggressive;
		set.aggroDist = 20.0f;
		set.aggroSpeed = 0.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Guard;
		set.wanderChance = 0;
		set.wanderDelayMin = 5;
		set.wanderDelayMax = 5;
		set.wanderSpeed = ship ? 0.5f : 0.0f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	};
	static const LuaAI::Settings turret = make(false);
	static const LuaAI::Settings ship = make(true);
	return forShip ? ship : turret;
}

void AgTurret::OnStartup(Entity* self) {
	// loadOnce, getVarables, CreateStates, oStart
	StartLuaAI(self, Settings(m_ForShip));

	self->SetVar<int32_t>(u"TickTime", 1);
	self->SetVar<int32_t>(u"currentTime", 1);
	EnableCombatAI(self, false);
	AddTickTimer(self);
	self->SetVar<int32_t>(u"building", 0);

	auto* const physics = self->GetComponent<ControllablePhysicsComponent>();
	if (!m_ForShip && physics) physics->SetGravityScale(0.0f);
	// SetStunImmunity { attack, interrupt } and SetStatusImmunity { pull to point, knockback }; interrupt immunity
	// is a status immunity in DLU
	if (physics) physics->SetStunImmunity(eStateChangeType::PUSH, self->GetObjectID(), true);
	auto* const destroyable = self->GetComponent<DestroyableComponent>();
	if (destroyable) destroyable->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, true, false, false, false, false, true);
}

void AgTurret::OnQuickBuildComplete(Entity* self, Entity* target) {
	EnableCombatAI(self, true);
	self->SetVar<int32_t>(u"building", 0);
	// SetParentObj: what it kills counts for the builder (the original's onUpdateMissionTask passes its mission
	// updates on to the player; DLU credits the owner directly)
	if (!m_ForShip && target) self->SetOwnerOverride(target->GetObjectID());
	self->CancelAllTimers();
	AddTickTimer(self);
}

void AgTurret::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	LuaAIScript::RegisterMessages(registrar);
	registrar.Register<&AgTurret::OnQuickBuildNotifyState>();
	registrar.Register<&AgTurret::OnQuickBuildStart>();
}

void AgTurret::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] const eQuickBuildState state = event.msg.state;
	// onRebuildCancel: only the AG turret has one
	if (m_ForShip || state != eQuickBuildState::INCOMPLETE) return;
	EnableCombatAI(self, false);
	self->SetVar<int32_t>(u"building", 0);
	const auto currentTime = self->GetVar<int32_t>(u"currentTime");
	if (currentTime >= 21) return;

	// A new turret where this one is, with the config the original gives it (owner = parent, a nil global)
	const auto position = self->GetPosition();
	std::u16string activatorPosition = GeneralUtils::to_u16string(position.x);
	activatorPosition.push_back(0x1f);
	activatorPosition += GeneralUtils::to_u16string(position.y);
	activatorPosition.push_back(0x1f);
	activatorPosition += GeneralUtils::to_u16string(position.z);

	EntityInfo info{};
	info.lot = QUICKBUILD_TURRET_LOT;
	info.pos = position;
	info.rot = self->GetRotation();
	info.settings.Insert<std::u16string>(u"rebuild_activators", activatorPosition);
	info.settings.Insert<int32_t>(u"respawn", 100000);
	info.settings.Insert<int32_t>(u"rebuild_reset_time", -1);
	info.settings.Insert<bool>(u"no_timed_spawn", true);
	info.settings.Insert<int32_t>(u"currentTime", currentTime);
	auto* const turret = Game::entityManager->CreateEntity(info);
	if (turret) Game::entityManager->ConstructEntity(turret);
}

void AgTurret::OnQuickBuildStart(Entity* self, GameMessages::RebuildStart& msg) {
	[[maybe_unused]] Entity* user = msg.user;
	GameMessages::LockNodeRotation lockNodeRotation;
	lockNodeRotation.target = self->GetObjectID();
	lockNodeRotation.nodeName = "base";
	lockNodeRotation.Send(UNASSIGNED_SYSTEM_ADDRESS);
	if (user) self->SetVar<LWOOBJID>(u"playerID", user->GetObjectID());
	self->SetVar<int32_t>(u"building", 1);
}

// onTimerDone replaces the shared one
void AgTurret::OnLuaTimerDone(Entity* self, const std::string& timerName) {
	if (timerName != "TickTime") return;
	const auto currentTime = self->GetVar<int32_t>(u"currentTime") + 1;
	self->SetVar<int32_t>(u"currentTime", currentTime);
	if (currentTime >= (m_ForShip ? KILL_TIME_FOR_SHIP : KILL_TIME) && self->GetVar<int32_t>(u"building") == 0) {
		EnableCombatAI(self, false);
		self->Smash(LWOOBJID_EMPTY);
		self->SetVar<int32_t>(u"currentTime", 0);
	}
	AddTickTimer(self);
}
