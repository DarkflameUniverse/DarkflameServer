#include <algorithm>
#include "ScriptComponent.h"
#include "RailActivatorComponent.h"
#include "ObjectMessages.h"
#include "CDClientManager.h"
#include "CDRailActivatorComponent.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "MovementMessages.h"
#include "QuickBuildComponent.h"
#include "Preconditions.h"
#include "Game.h"
#include "CppScripts.h"
#include "Logger.h"
#include "RenderComponent.h"
#include "PlayerForcedMovementComponent.h"
#include "CharacterComponent.h"
#include "EntityManager.h"
#include "eStateChangeType.h"

RailActivatorComponent::RailActivatorComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&RailActivatorComponent::OnRequestUse);
	RegisterMsg(&RailActivatorComponent::MsgRequestRailActivatorState);
	RegisterMsg(&RailActivatorComponent::MsgGetRailInfo);
	RegisterMsg(&RailActivatorComponent::MsgPlayerRailArrivedNotification);
}

bool RailActivatorComponent::MsgRequestRailActivatorState(GameMessages::NetGameMsgEvent<GameMessages::RequestRailActivatorState>& event) {
	// Only a client asks; the answer goes to it alone
	if (!event.IsFromClient()) return false;
	GameMessages::NotifyRailActivatorStateChange notify;
	notify.target = m_Parent->GetObjectID();
	notify.bActive = m_Active;
	notify.SendToClient(event.sysAddr);
	return true;
}

bool RailActivatorComponent::MsgPlayerRailArrivedNotification(GameMessages::NetGameMsgEvent<GameMessages::PlayerRailArrivedNotification>& event) {
	// The client sends this to the rail activator that started its rail, so the sender is the rider: the player at the
	// address, and one that is on this rail
	auto* const rider = event.sender;
	if (!event.IsFromClient() || !rider) return false;
	if (std::find(m_EntitiesOnRail.begin(), m_EntitiesOnRail.end(), rider->GetObjectID()) == m_EntitiesOnRail.end()) return false;
	ScriptComponent::Forward(*m_Parent, event);
	// The activator tells the scripts that asked to hear of its riders
	m_Parent->NotifyPlayerRailArrived(event.msg.pathName, event.msg.waypointNumber);
	return true;
}

// The RailActivatorComponent row
void RailActivatorComponent::LoadDataFromTemplate() {
	const auto tableData = CDClientManager::GetTable<CDRailActivatorComponentTable>()->GetEntryByID(m_ComponentID);

	m_StartSound = tableData.startSound;
	m_loopSound = tableData.loopSound;
	m_StopSound = tableData.stopSound;

	m_StartAnimation = tableData.startAnimation;
	m_LoopAnimation = tableData.loopAnimation;
	m_StopAnimation = tableData.stopAnimation;

	m_StartEffect = tableData.startEffectID;
	m_LoopEffect = tableData.loopEffectID;
	m_StopEffect = tableData.stopEffectID;

	// The client reads DamageImmune, NoAggro and ShowNameBillboard from the row in
	// LWOPlayerForcedMovementComponent::LoadRailData
	m_DamageImmune = tableData.damageImmune;
	m_NoAggro = tableData.noAggro;
	m_ShowNameBillboard = tableData.showNameBillboard;
	m_CameraLocked = tableData.cameraLocked;
	m_CollisionEnabled = tableData.playerCollision;
	m_Preconditions = tableData.preconditions;
}

// The level config: a key, when there, replaces the row's value, as StartRailMovement's flags replace the row's in
// msgStartRailMovement unless bUseDB is set
void RailActivatorComponent::LoadConfigData() {
	m_Path = m_Parent->GetVar<std::u16string>(u"rail_path");
	m_PathDirection = m_Parent->GetVar<bool>(u"rail_path_direction");
	m_PathStart = m_Parent->GetVar<uint32_t>(u"rail_path_start");

	const auto levelOr = [this](const std::u16string& key, const bool tableValue) {
		return m_Parent->HasVar(key) ? m_Parent->GetVar<bool>(key) : tableValue;
	};
	m_DamageImmune = levelOr(u"rail_activator_damage_immune", m_DamageImmune);
	m_NoAggro = levelOr(u"rail_no_aggro", m_NoAggro);
	m_NotifyArrived = m_Parent->GetVar<bool>(u"rail_notify_activator_arrived");
	m_ShowNameBillboard = levelOr(u"rail_show_name_billboard", m_ShowNameBillboard);
	m_UseDB = m_Parent->GetVar<bool>(u"rail_use_db");
	m_Active = levelOr(u"rail_activator_active", true);
}

RailActivatorComponent::~RailActivatorComponent() = default;

bool RailActivatorComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	auto* quickBuildComponent = m_Parent->GetComponent<QuickBuildComponent>();
	if (quickBuildComponent != nullptr && quickBuildComponent->GetState() != eQuickBuildState::COMPLETED)
		return true;

	// LWORailActivatorComponent::msgCheckUseRequirements: after the quick build, the row's preconditions
	// have to pass and the rail has to be on; the client does not send a use otherwise ("-1": the table has none)
	if (!m_Active) return true;
	if (!m_Preconditions.empty() && m_Preconditions != "-1" && !PreconditionExpression(m_Preconditions).Check(originator)) return true;

	if (quickBuildComponent != nullptr) {
		// Don't want it to be destroyed while a player is using it
		quickBuildComponent->SetResetTime(quickBuildComponent->GetResetTime() + 10.0f);
	}

	m_EntitiesOnRail.push_back(originator->GetObjectID());

	// Start the initial effects
	if (!m_StartEffect.second.empty()) {
		GameMessages::PlayFXEffect(originator->GetObjectID(), m_StartEffect.first, m_StartEffect.second, std::to_string(m_StartEffect.first)).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
	
	float animationLength = 0.5f;
	if (!m_StartAnimation.empty()) {
		animationLength = RenderComponent::PlayAnimation(originator, m_StartAnimation);
	}

	const auto originatorID = originator->GetObjectID();

	m_Parent->AddCallbackTimer(animationLength, [originatorID, this]() {
		auto* originator = Game::entityManager->GetEntity(originatorID);

		if (originator == nullptr) {
			return;
		}

		GameMessages::StartRailMovement startRail;
		startRail.target = originator->GetObjectID();
		startRail.pathName = m_Path;
		startRail.startSound = m_StartSound;
		startRail.loopSound = m_loopSound;
		startRail.stopSound = m_StopSound;
		startRail.pathStart = m_PathStart;
		startRail.goForward = m_PathDirection;
		startRail.bDamageImmune = m_DamageImmune;
		startRail.bNoAggro = m_NoAggro;
		startRail.bNotifyActor = m_NotifyArrived;
		startRail.bShowNameBillboard = m_ShowNameBillboard;
		startRail.bCameraLocked = m_CameraLocked;
		startRail.bCollisionEnabled = m_CollisionEnabled;
		startRail.bUseDB = m_UseDB;
		startRail.railActivatorComponentID = m_ComponentID;
		startRail.railActivatorObjectID = m_Parent->GetObjectID();
		startRail.Send(originator->GetSystemAddress());
		SetRailStun(*originator, eStateChangeType::PUSH);
		});
	return true;
}

void RailActivatorComponent::SetRailStun(const Entity& rider, const eStateChangeType change) {
	GameMessages::SetStunned stun;
	stun.target = rider.GetObjectID();
	stun.StateChangeType = change;
	stun.bCantAttack = true;
	stun.bCantEquip = true;
	stun.bCantInteract = true;
	stun.bCantMove = true;
	stun.bCantTurn = true;
	stun.bCantUseItem = true;
	stun.bIgnoreImmunity = true;
	stun.Send(rider.GetSystemAddress());

	GameMessages::SetStunImmunity immunity;
	immunity.target = rider.GetObjectID();
	immunity.Caster = rider.GetObjectID();
	immunity.StateChangeType = change;
	immunity.bImmuneToStunAttack = true;
	immunity.bImmuneToStunEquip = true;
	immunity.bImmuneToStunInteract = true;
	immunity.bImmuneToStunJump = true;
	immunity.bImmuneToStunMove = true;
	immunity.bImmuneToStunTurn = true;
	immunity.bImmuneToStunUseItem = true;
	immunity.Send(rider.GetSystemAddress());
}

void RailActivatorComponent::OnRailMovementReady(Entity* originator) const {
	// Only the rail the player rides starts its movement (live sent no stun here: it came with StartRailMovement)
	if (std::find(m_EntitiesOnRail.begin(), m_EntitiesOnRail.end(), originator->GetObjectID()) != m_EntitiesOnRail.end()) {
		// Stop the initial effects
		if (!m_StartEffect.second.empty()) {
			GameMessages::StopFXEffect(originator->GetObjectID(), false, std::to_string(m_StartEffect.first)).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		// Start the looping effects
		if (!m_LoopEffect.second.empty()) {
			GameMessages::PlayFXEffect(originator->GetObjectID(), m_LoopEffect.first, m_LoopEffect.second, std::to_string(m_LoopEffect.first)).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		if (!m_LoopAnimation.empty()) {
			RenderComponent::PlayAnimation(originator, m_LoopAnimation);
		}

		GameMessages::SetRailMovement setRail;
		setRail.target = originator->GetObjectID();
		setRail.pathGoForward = m_PathDirection;
		setRail.pathName = m_Path;
		setRail.pathStart = m_PathStart;
		setRail.railActivatorComponentID = m_ComponentID;
		setRail.railActivatorObjectID = m_Parent->GetObjectID();
		setRail.Send(originator->GetSystemAddress());
		SetRiderOnRail(*originator, true);
	}
}

void RailActivatorComponent::SetRiderOnRail(Entity& rider, const bool onRail) {
	// Live serialized the rider as on the rail once the rail movement was set, and off it when their client said
	// the movement was over, so other clients (and ones that see the rider later) know
	auto* const forcedMovement = rider.GetComponent<PlayerForcedMovementComponent>();
	if (!forcedMovement || forcedMovement->GetPlayerOnRail() == onRail) return;
	forcedMovement->SetPlayerOnRail(onRail);
	// Live never wrote the forced movement block without the character's current activity (unchanged on a rail)
	auto* const character = rider.GetComponent<CharacterComponent>();
	if (character) character->RewriteCurrentActivity();
	Game::entityManager->SerializeEntity(rider);
}

void RailActivatorComponent::OnCancelRailMovement(Entity* originator) {
	// Only the rail the player rides (the stun is popped once by the player's forced movement component)
	if (std::find(m_EntitiesOnRail.begin(), m_EntitiesOnRail.end(), originator->GetObjectID()) != m_EntitiesOnRail.end()) {
		auto* quickBuildComponent = m_Parent->GetComponent<QuickBuildComponent>();

		if (quickBuildComponent != nullptr) {
			// Set back reset time
			quickBuildComponent->SetResetTime(quickBuildComponent->GetResetTime() - 10.0f);
		}

		// Stop the looping effects
		if (!m_LoopEffect.second.empty()) {
			GameMessages::StopFXEffect(originator->GetObjectID(), false, std::to_string(m_LoopEffect.first)).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		// Start the end effects
		if (!m_StopEffect.second.empty()) {
			GameMessages::PlayFXEffect(originator->GetObjectID(), m_StopEffect.first, m_StopEffect.second, std::to_string(m_StopEffect.first)).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		if (!m_StopAnimation.empty()) {
			RenderComponent::PlayAnimation(originator, m_StopAnimation);
		}

		// Remove the player after they've signalled they're done railing
		m_EntitiesOnRail.erase(std::remove(m_EntitiesOnRail.begin(), m_EntitiesOnRail.end(),
			originator->GetObjectID()), m_EntitiesOnRail.end());
		SetRiderOnRail(*originator, false);
	}
}

bool RailActivatorComponent::MsgGetRailInfo(GameMessages::GetRailInfo& msg) {
	msg.pathName = m_Path;
	msg.pathStart = m_PathStart;
	msg.pathGoForward = m_PathDirection;
	return true;
}
