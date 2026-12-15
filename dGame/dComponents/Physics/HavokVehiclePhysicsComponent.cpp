#include "HavokVehiclePhysicsComponent.h"
#include "CDClientManager.h"
#include "CDVehicleTables.h"
#include "RacingMessages.h"
#include "RacingStatsComponent.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "Amf3.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "SimplePhysicsComponent.h"
#include "CharacterComponent.h"
#include "CheatDetection.h"
#include "Game.h"
#include "Logger.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "eRacingTaskParam.h"
#include "eMissionTaskType.h"
#include "MissionComponent.h"
#include "SkillComponent.h"
#include "CDClientManager.h"
#include "CDObjectSkillsTable.h"

HavokVehiclePhysicsComponent::HavokVehiclePhysicsComponent(Entity* parent, const int32_t componentID) : PhysicsComponent(parent, componentID) {
	RegisterMsg(&HavokVehiclePhysicsComponent::OnGetObjectReportInfo);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgGetIsOnRail);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgVehicleNotifyHitImaginationServer);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgRacingPlayerEvent);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgVehicleNotifyHitWeaponPowerupServer);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgVehicleSetWheelLockState);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgVehicleNotifyServerAddPassiveBoostAction);
	RegisterMsg(&HavokVehiclePhysicsComponent::MsgVehicleNotifyServerRemovePassiveBoostAction);

	m_Velocity = NiPoint3Constant::ZERO;
	m_AngularVelocity = NiPoint3Constant::ZERO;
	m_IsOnGround = true;
	m_IsOnRail = false;
	m_DirtyPosition = true;
	m_EndBehavior = GeneralUtils::GenerateRandomNumber<uint32_t>(0, 7);
}

void HavokVehiclePhysicsComponent::SetVelocity(const NiPoint3& vel) {
	if (vel == m_Velocity) return;
	m_DirtyPosition = true;
	m_Velocity = vel;
}

void HavokVehiclePhysicsComponent::SetAngularVelocity(const NiPoint3& vel) {
	if (vel == m_AngularVelocity) return;
	m_DirtyPosition = true;
	m_AngularVelocity = vel;
}

void HavokVehiclePhysicsComponent::SetIsOnGround(bool val) {
	if (val == m_IsOnGround) return;
	m_DirtyPosition = true;
	m_IsOnGround = val;
}

void HavokVehiclePhysicsComponent::SetIsOnRail(bool val) {
	if (val == m_IsOnRail) return;
	m_DirtyPosition = true;
	m_IsOnRail = val;
}

void HavokVehiclePhysicsComponent::ProcessPositionUpdate(const PositionUpdate& update, const float ping) {
	SetPosition(update.position);
	SetRotation(update.rotation);
	SetIsOnGround(update.onGround);
	SetIsOnRail(update.onRail);
	SetVelocity(update.velocity);
	SetAngularVelocity(update.angularVelocity);
	SetRemoteInputInfo(update.remoteInputInfo);
	SetRemoteInputPing(ping);
}

void HavokVehiclePhysicsComponent::SetRemoteInputInfo(const RemoteInputInfo& remoteInputInfo) {
	if (remoteInputInfo == m_RemoteInputInfo) return;
	this->m_RemoteInputInfo = remoteInputInfo;
	m_DirtyPosition = true;
}

void HavokVehiclePhysicsComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(bIsInitialUpdate || m_DirtyPosition);

	if (bIsInitialUpdate || m_DirtyPosition) {
		m_DirtyPosition = false;
		outBitStream.Write(m_Position.x);
		outBitStream.Write(m_Position.y);
		outBitStream.Write(m_Position.z);

		outBitStream.Write(m_Rotation.x);
		outBitStream.Write(m_Rotation.y);
		outBitStream.Write(m_Rotation.z);
		outBitStream.Write(m_Rotation.w);

		outBitStream.Write(m_IsOnGround);
		outBitStream.Write(m_IsOnRail);

		bool isNotZero = m_Velocity != NiPoint3Constant::ZERO;
		outBitStream.Write(isNotZero);
		if (isNotZero) {
			outBitStream.Write(m_Velocity.x);
			outBitStream.Write(m_Velocity.y);
			outBitStream.Write(m_Velocity.z);
		}

		isNotZero = m_AngularVelocity != NiPoint3Constant::ZERO;
		outBitStream.Write(isNotZero);
		if (isNotZero) {
			outBitStream.Write(m_AngularVelocity.x);
			outBitStream.Write(m_AngularVelocity.y);
			outBitStream.Write(m_AngularVelocity.z);
		}

		outBitStream.Write0(); // local_space_info. TODO: Implement this

		// This structure only has this bool flag set to false if a ptr to the peVehicle is null, which we don't have
		// therefore, this will always be 1, even if all the values in the structure are 0.
		outBitStream.Write1(); // has remote_input_info
		outBitStream.Write(m_RemoteInputInfo.m_RemoteInputX);
		outBitStream.Write(m_RemoteInputInfo.m_RemoteInputY);
		outBitStream.Write(m_RemoteInputInfo.m_IsPowersliding);
		outBitStream.Write(m_RemoteInputInfo.m_IsModified);


		// The driver's ping in milliseconds; live wrote 0 in every construction
		outBitStream.Write(bIsInitialUpdate ? 0.0f : m_RemoteInputPing);

		if (!bIsInitialUpdate) {
			outBitStream.Write0();
		}
	}

	if (bIsInitialUpdate) {
		outBitStream.Write<uint8_t>(m_EndBehavior);
		outBitStream.Write1(); // is input locked?
	}

	// The wheel lock the driver's client last reported, and while locked its extra friction
	outBitStream.Write(m_WheelLocked);
	if (m_WheelLocked) outBitStream.Write(m_WheelLockExtraFriction);
}

bool HavokVehiclePhysicsComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	PhysicsComponent::OnGetObjectReportInfo(reportInfo);
	if (!reportInfo.subCategory) {
		return false;
	}

	auto& info = reportInfo.subCategory->PushDebug("Havok Vehicle Physics Info");

	auto& velocity = info.PushDebug("Velocity").PushDebug(m_Velocity);

	auto& angularVelocity = info.PushDebug("Angular Velocity").PushDebug(m_AngularVelocity);

	info.PushDebug<AMFBoolValue>("Is On Ground") = m_IsOnGround;
	info.PushDebug<AMFBoolValue>("Is On Rail") = m_IsOnRail;
	info.PushDebug<AMFIntValue>("End Behavior") = m_EndBehavior;

	auto& remoteInputInfo = info.PushDebug("Remote Input Info");
	remoteInputInfo.PushDebug<AMFDoubleValue>("Remote Input X") = m_RemoteInputInfo.m_RemoteInputX;
	remoteInputInfo.PushDebug<AMFDoubleValue>("Remote Input Y") = m_RemoteInputInfo.m_RemoteInputY;
	remoteInputInfo.PushDebug<AMFBoolValue>("Is Powersliding") = m_RemoteInputInfo.m_IsPowersliding;
	remoteInputInfo.PushDebug<AMFBoolValue>("Is Modified") = m_RemoteInputInfo.m_IsModified;
	return true;
}

float HavokVehiclePhysicsComponent::GetVehicleStat(const std::string& havokStat) const {
	float value = 0.0f;
	if (const auto* const row = CDClientManager::GetTable<CDVehiclePhysicsTable>()->GetByID(static_cast<uint32_t>(GetComponentID()))) {
		const auto it = row->find(havokStat);
		if (it != row->end()) value = it->second;
	}

	GameMessages::GetRacingStatModifiers stats;
	stats.Send(m_Parent->GetObjectID());
	for (const auto& map : CDClientManager::GetTable<CDVehicleStatMapTable>()->GetEntries()) {
		if (map.havokStat == havokStat) value += RacingStatsComponent::GetByStatName(stats.modifiers, map.moduleStat) * map.havokChangePerModuleStat;
	}
	return value;
}

void HavokVehiclePhysicsComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto havokVehiclePhysicsComponentID = state.GetComponentID(eReplicaComponentType::HAVOK_VEHICLE_PHYSICS);
	// The client makes simple physics instead for use_simple_physics, and none for objectWorldState 2
	if (havokVehiclePhysicsComponentID > 0 && entity.HasVar(u"use_simple_physics")) {
		if (!entity.HasComponent(eReplicaComponentType::SIMPLE_PHYSICS)) entity.AddComponent<SimplePhysicsComponent>(havokVehiclePhysicsComponentID);
	} else if (havokVehiclePhysicsComponentID > 0 && !(entity.HasVar(u"objectWorldState") && entity.GetVarAs<int32_t>(u"objectWorldState") == 2)) {
		auto* havokVehiclePhysicsComponent = entity.AddComponent<HavokVehiclePhysicsComponent>(havokVehiclePhysicsComponentID);
		havokVehiclePhysicsComponent->SetPosition(entity.GetDefaultPosition());
		havokVehiclePhysicsComponent->SetRotation(entity.GetDefaultRotation());
	}
}

bool HavokVehiclePhysicsComponent::TakesPickup(const Entity& pickup, const SystemAddress& sysAddr, const bool fromClient) const {
	const auto& vehicle = *m_Parent;

	// A player reports the pickups their own vehicle drove through
	if (fromClient && !CheatDetection::IsSendersPlayer(vehicle.GetObjectID(), sysAddr)) {
		LOG("Object %llu (LOT %i) is not the vehicle of the player that reported a pickup for it", vehicle.GetObjectID(), vehicle.GetLOT());
		return false;
	}

	// Pickups are objects of a race track, and never a player, a vehicle or the zone's own object
	const auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (!zoneControl || !RacingControlComponent::Of(zoneControl)
		|| &pickup == zoneControl || pickup.IsPlayer()
		|| pickup.GetComponent<PossessableComponent>() || pickup.GetComponent<PossessorComponent>()) {
		LOG("Object %llu (LOT %i) is not a pickup of a race track", pickup.GetObjectID(), pickup.GetLOT());
		return false;
	}
	return true;
}

Entity* HavokVehiclePhysicsComponent::GetDriver() const {
	// The sender is the vehicle; credit its driver if it has one.
	auto* const possessableComponent = m_Parent->GetComponent<PossessableComponent>();
	if (possessableComponent == nullptr) return m_Parent;
	return Game::entityManager->GetEntity(possessableComponent->GetPossessor());
}

bool HavokVehiclePhysicsComponent::MsgVehicleNotifyHitImaginationServer(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyHitImaginationServer>& event) {
	auto* const pickup = Game::entityManager->GetEntity(event.msg.pickupObjID);
	if (pickup == nullptr) {
		return false;
	}
	if (!TakesPickup(*pickup, event.sysAddr, event.IsFromClient())) {
		return false;
	}
	auto* const entity = GetDriver();
	if (entity == nullptr) {
		return true;
	}

	auto* characterComponent = entity->GetComponent<CharacterComponent>();
	if (characterComponent != nullptr) {
		characterComponent->UpdatePlayerStatistic(RacingImaginationPowerUpsCollected);
	}

	pickup->OnFireEventServerSide(entity, "powerup");

	pickup->Kill(entity);
	return true;
}

uint32_t HavokVehiclePhysicsComponent::GetWeaponPowerupSkill(const LOT pickupLot) {
	for (const auto& entry : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(pickupLot)) {
		if (entry.castOnType == WEAPON_POWERUP_CAST_ON_TYPE) return entry.skillID;
	}
	return 0;
}

bool HavokVehiclePhysicsComponent::MsgVehicleNotifyHitWeaponPowerupServer(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyHitWeaponPowerupServer>& event) {
	// The pickup may be gone already: another racer took it first
	auto* const pickup = Game::entityManager->GetEntity(event.msg.pickupObjID);
	if (pickup == nullptr) {
		return false;
	}
	if (!TakesPickup(*pickup, event.sysAddr, event.IsFromClient())) {
		return false;
	}
	auto* const driver = GetDriver();
	if (driver == nullptr) {
		return true;
	}

	// What the weapon gives: the pickup's script answers (RACE_*_POWERUP_SERVER); its skill unless the script names one
	GameMessages::VehicleGetWeaponPowerupStats stats;
	stats.target = pickup->GetObjectID();
	pickup->HandleMsg(stats);
	const auto skillID = stats.iSkillID != -1 ? static_cast<uint32_t>(stats.iSkillID) : GetWeaponPowerupSkill(pickup->GetLOT());
	if (skillID == 0) {
		LOG("Object %llu (LOT %i) is not a weapon pickup", pickup->GetObjectID(), pickup->GetLOT());
		return false;
	}

	auto* const skillComponent = m_Parent->GetComponent<SkillComponent>();
	if (skillComponent != nullptr) {
		// The weapon cast type: the car fires the first of its skills of that type when the driver casts
		skillComponent->AddTemporarySkill(skillID, stats.iTimesCanCast, stats.fTimeSecs, driver->GetSystemAddress(), WEAPON_POWERUP_CAST_ON_TYPE);
	}

	pickup->Kill(driver);
	return true;
}

bool HavokVehiclePhysicsComponent::MsgVehicleSetWheelLockState(GameMessages::NetGameMsgEvent<GameMessages::VehicleSetWheelLockState>& event) {
	// Only the driver's client reports its wheels
	if (event.IsFromClient() && !CheatDetection::IsSendersPlayer(m_Parent->GetObjectID(), event.sysAddr)) return false;
	SetWheelLock(event.msg.bLocked, event.msg.bExtraFriction);
	return true;
}

void HavokVehiclePhysicsComponent::SetWheelLock(const bool locked, const bool extraFriction) {
	if (locked == m_WheelLocked && extraFriction == m_WheelLockExtraFriction) return;
	m_WheelLocked = locked;
	m_WheelLockExtraFriction = extraFriction;
	Game::entityManager->SerializeEntity(m_Parent);
}

bool HavokVehiclePhysicsComponent::MsgVehicleNotifyServerAddPassiveBoostAction(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyServerAddPassiveBoostAction>&) {
	return true;
}

bool HavokVehiclePhysicsComponent::MsgVehicleNotifyServerRemovePassiveBoostAction(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyServerRemovePassiveBoostAction>&) {
	return true;
}

bool HavokVehiclePhysicsComponent::MsgGetIsOnRail(GameMessages::GetIsOnRail& msg) {
	msg.bIsOnRail = GetIsOnRail();
	return true;
}

bool HavokVehiclePhysicsComponent::MsgRacingPlayerEvent(GameMessages::RacingPlayerEvent& msg) {
	if (msg.eventType != eRacingPlayerEventType::SMASHED_SOMETHING) return true;
	auto* const driver = GetDriver();
	if (!driver) return true;
	if (auto* const character = driver->GetComponent<CharacterComponent>()) character->UpdatePlayerStatistic(RacingSmashablesSmashed);
	auto* const missions = driver->GetComponent<MissionComponent>();
	if (!missions) return true;
	missions->Progress(eMissionTaskType::RACING, 0, static_cast<LWOOBJID>(eRacingTaskParam::SMASHABLES));
	const auto* const smashed = Game::entityManager->GetEntity(msg.objectID);
	if (smashed) missions->Progress(eMissionTaskType::RACING, smashed->GetLOT(), static_cast<LWOOBJID>(eRacingTaskParam::SMASH_SPECIFIC_SMASHABLE));
	return true;
}
