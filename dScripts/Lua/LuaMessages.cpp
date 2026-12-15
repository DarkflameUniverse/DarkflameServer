#include "LuaMessages.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "LuaGlue.h"
#include "LuaObject.h"
#include "PossessableComponent.h"
#include "DestroyableComponent.h"
#include "SkillComponent.h"
#include "MissionComponent.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "BuffComponent.h"
#include "PlayerMessages.h"
#include "ZoneMessages.h"
#include "MissionMessages.h"
#include "ActivityMessages.h"
#include "MovementMessages.h"
#include "ScriptMessages.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "PetMessages.h"
#include "BuildingMessages.h"
#include "RacingMessages.h"
#include "PropertyMessages.h"
#include "GeneralUtils.h"

// The enums the glue reads by name (the message headers only declare them)
#include "eStateChangeType.h"
#include "BaseCombatAIComponent.h"

namespace {
	// An enum name in capitals, for keys flagged "name": "upper"
	[[maybe_unused]] std::string UpperName(const std::string_view name) {
		std::string upper(name);
		for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		return upper;
	}
}

#include "LuaMessageGlue.inc"

const Lua::Messages::Callback* Lua::Messages::FindCallback(MessageType::Game id) {
	for (const auto& callback : GetCallbacks()) {
		if (callback.id == id) return &callback;
	}
	return nullptr;
}

bool Lua::Messages::ReadTarget(lua_State* L, int64_t& target) {
	const auto id = Lua::Object::ToID(L, 1);
	if (!id) return false;
	target = *id;
	return true;
}

void Lua::Messages::SendNetwork(lua_State* L, int32_t table, const GameMessages::NetGameMsg& msg, Route route) {
	Entity* reroute = nullptr;
	Entity* ignore = nullptr;
	if (table) {
		Lua::Glue::ReadObject(L, table, "rerouteID", reroute);
		Lua::Glue::ReadObject(L, table, "ignoreID", ignore);
	}
	if (reroute) {
		// only that player's client; nothing when it isn't a player
		if (reroute->IsPlayer()) msg.SendToClient(reroute->GetSystemAddress());
		return;
	}
	if (ignore && ignore->IsPlayer()) {
		msg.BroadcastExcept(ignore->GetSystemAddress());
		return;
	}
	if (route == Route::OWNER) {
		auto* owner = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
		if (owner && !owner->IsPlayer()) {
			const auto* const possessable = owner->GetComponent<PossessableComponent>();
			owner = possessable ? Game::entityManager->GetEntity(possessable->GetPossessor()) : nullptr;
		}
		if (owner && owner->IsPlayer()) msg.SendToClient(owner->GetSystemAddress());
		return;
	}
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void Lua::Messages::SendLocal(GameMessages::GameMsg& msg) {
	msg.Send();
}

void Lua::Messages::SendGet(GameMessages::GameMsg& msg) {
	auto* const target = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (target) target->HandleMsg(msg);
}

void Lua::Messages::SetNameFromLua(GameMessages::SetName& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	if (!entity->IsPlayer()) entity->SetVar<std::string>(u"npcName", GeneralUtils::UTF16ToWTF8(msg.name));
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void Lua::Messages::CastSkillFromLua(GameMessages::CastSkillRequest& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const skill = entity ? entity->GetComponent<SkillComponent>() : nullptr;
	if (!skill) return;
	skill->CastSkill(msg.skillID, msg.optionalTargetID, msg.optionalOriginatorID, msg.iCastType);
}

void Lua::Messages::ResetMissionsFromLua(GameMessages::ResetMissions& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const missions = entity ? entity->GetComponent<MissionComponent>() : nullptr;
	if (missions && msg.missionID > 0) missions->ResetMission(msg.missionID);
}

void Lua::Messages::CancelMissionFromLua(GameMessages::CancelMission& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const missions = entity ? entity->GetComponent<MissionComponent>() : nullptr;
	if (!missions || msg.missionID <= 0) return;
	missions->RemoveMission(static_cast<uint32_t>(msg.missionID));
	msg.Send(entity->GetSystemAddress());
}

void Lua::Messages::RequestLeaderboardFromLua(GameMessages::RequestActivitySummaryLeaderboardData& msg) {
	if (!Game::entityManager) return;
	Entity* user = nullptr;
	for (const auto id : { msg.scriptUser, msg.target, msg.targetID }) {
		auto* const entity = id != LWOOBJID_EMPTY ? Game::entityManager->GetEntity(id) : nullptr;
		if (entity && entity->IsPlayer()) {
			user = entity;
			break;
		}
		// A user that is named is the one asked for, player or not
		if (id == msg.scriptUser && id != LWOOBJID_EMPTY) return;
	}
	if (!user) return;
	msg.target = user->GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::RequestActivitySummaryLeaderboardData> event(msg);
	user->HandleMsg(event);
}

void Lua::Messages::ResurrectFromLua(GameMessages::Resurrect& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	auto* const destroyable = entity->GetComponent<DestroyableComponent>();
	if (destroyable && destroyable->GetIsDead()) {
		if (!destroyable->GetIsResurrecting()) destroyable->Resurrect();
		return;
	}
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void Lua::Messages::ActivityStartFromLua(GameMessages::ActivityStart& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	GameMessages::SetActivityParams active;
	active.target = msg.target;
	active.modifyActivityActive = true;
	active.activityActive = true;
	entity->HandleMsg(active);
}

void Lua::Messages::TransferToZoneFromLua(GameMessages::TransferToZone& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const character = entity ? entity->GetComponent<CharacterComponent>() : nullptr;
	if (!character || msg.zoneID == 0) return;
	character->SendToZone(msg.zoneID, msg.cloneID);
}

void Lua::Messages::SmashFromLua(GameMessages::Smash& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (entity) entity->Smash(msg.killerID, eKillType::VIOLENT);
}

void Lua::Messages::KillFromLua(GameMessages::Die& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	if (auto* const destroyable = entity->GetComponent<DestroyableComponent>()) {
		const DeathDirection direction{ msg.directionRelative_AngleXZ, msg.directionRelative_AngleY, msg.directionRelative_Force };
		destroyable->Smash(msg.killerID, msg.killType, msg.deathType, 0, direction);
		return;
	}
	entity->Kill(Game::entityManager->GetEntity(msg.killerID), msg.killType);
}

void Lua::Messages::NotifyPetFromLua(GameMessages::NotifyPet& msg) {
	GameMessages::ClientNotifyPet notify;
	notify.target = msg.target;
	notify.ObjIDSource = msg.ObjIDSource;
	notify.iPetNotificationType = msg.iPetNotificationType;
	notify.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void Lua::Messages::SetStatusImmunityFromLua(GameMessages::SetStatusImmunity& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const destroyable = entity ? entity->GetComponent<DestroyableComponent>() : nullptr;
	if (!destroyable) return;
	destroyable->SetStatusImmunity(msg.StateChangeType, msg.bImmuneToBasicAttack, msg.bImmuneToDOT, msg.bImmuneToKnockback,
		msg.bImmuneToInterrupt, msg.bImmuneToSpeed, msg.bImmuneToImaginationGain, msg.bImmuneToImaginationLoss,
		msg.bImmuneToQuickbuildInterrupt, msg.bImmuneToPullToPoint);
}

void Lua::Messages::SetPositionFromLua(GameMessages::SetPosition& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	entity->SetPosition(msg.pos);
	if (!msg.bSetVarOnly) Game::entityManager->SerializeEntity(entity);
}

void Lua::Messages::SetStunImmunityFromLua(GameMessages::SetStunImmunity& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const physics = entity ? entity->GetComponent<ControllablePhysicsComponent>() : nullptr;
	if (!physics) return;
	physics->SetStunImmunity(msg.StateChangeType, msg.Caster, msg.bImmuneToStunAttack, msg.bImmuneToStunEquip,
		msg.bImmuneToStunInteract, msg.bImmuneToStunJump, msg.bImmuneToStunMove, msg.bImmuneToStunTurn, msg.bImmuneToStunUseItem);
}

void Lua::Messages::RemoveBuffFromLua(GameMessages::RemoveBuff& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const buffs = entity ? entity->GetComponent<BuffComponent>() : nullptr;
	if (!buffs) return;
	buffs->RemoveBuff(static_cast<int32_t>(msg.uiBuffID), msg.bFromUnEquip, msg.bRemoveImmunity, false, msg.bFromRemoveBehavior);
}

void Lua::Messages::SetCurrencyFromLua(GameMessages::SetCurrency& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	auto* const character = entity ? entity->GetComponent<CharacterComponent>() : nullptr;
	if (!character || msg.currency < 0) return;
	character->SetCoins(msg.currency, msg.sourceType);
}

void Lua::Messages::SetLinearVelocityFromLua(GameMessages::SetLinearVelocity& msg) {
	auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (!entity) return;
	entity->SetVelocity(msg.linVelocity);
	Game::entityManager->SerializeEntity(entity);
}
