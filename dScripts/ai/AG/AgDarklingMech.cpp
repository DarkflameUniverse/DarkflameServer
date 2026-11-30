#include "AgDarklingMech.h"

#include "Entity.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "DestroyableComponent.h"
#include "GeneralUtils.h"
#include "dNavMesh.h"
#include "dpWorld.h"

const LuaAI::Settings& AgDarklingMech::Settings() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.suspendLuaAI = true;
		set.suspendLuaMovementAI = true;
		set.aggroRadius = 30.0f;
		set.tetherRadius = 101.0f;
		set.tetherSpeed = 8.0f;
		set.wanderRadius = 8;
		set.aggression = LuaAI::Aggression::Aggressive;
		set.aggroDist = 3.0f;
		set.aggroSpeed = 2.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Wander;
		set.wanderChance = 100;
		set.wanderDelayMin = 3;
		set.wanderDelayMax = 6;
		set.wanderSpeed = 1.0f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	}();
	return settings;
}

void AgDarklingMech::OnStartup(Entity* self) {
	// loadOnce, getVarables, CreateStates, oStart
	StartLuaAI(self, Settings());
	auto* const destroyable = self->GetComponent<DestroyableComponent>();
	if (destroyable) destroyable->SetFaction(FACTION);
}

void AgDarklingMech::OnLuaDie(Entity* self, Entity* killer) {
	auto* const machine = GetMachine(self);
	if (machine) machine->SetState(LuaAI::State::AiDisable);

	const auto position = self->GetPosition();
	std::u16string activatorPosition = GeneralUtils::to_u16string(position.x);
	activatorPosition.push_back(0x1f);
	activatorPosition += GeneralUtils::to_u16string(position.y);
	activatorPosition.push_back(0x1f);
	activatorPosition += GeneralUtils::to_u16string(position.z);

	EntityInfo info{};
	info.lot = QUICKBUILD_TURRET_LOT;
	// PHYSICS:GetTerrainHeightPosition: the ground under it
	info.pos = position;
	if (dpWorld::GetNavMesh()) info.pos.y = dpWorld::GetNavMesh()->GetHeightAtPoint(position);
	info.rot = self->GetRotation();
	// owner = msg.killerID
	info.spawnerID = killer ? killer->GetObjectID() : LWOOBJID_EMPTY;
	info.settings.Insert<std::u16string>(u"rebuild_activators", activatorPosition);
	info.settings.Insert<int32_t>(u"respawn", 100000);
	info.settings.Insert<int32_t>(u"rebuild_reset_time", -1);
	info.settings.Insert<bool>(u"no_timed_spawn", true);
	info.settings.Insert<int32_t>(u"currentTime", 0);
	info.settings.Insert<std::u16string>(u"CheckPrecondition", u"21");
	auto* const turret = Game::entityManager->CreateEntity(info);
	if (turret) Game::entityManager->ConstructEntity(turret);
}
