#pragma once

#include "BitStream.h"
#include "Entity.h"
#include "PhysicsComponent.h"
#include "eReplicaComponentType.h"
#include "PositionUpdate.h"

struct ObjectLoadState;

namespace GameMessages {
	struct GetIsOnRail;
	struct VehicleNotifyHitImaginationServer;
	struct RacingPlayerEvent;
	struct VehicleNotifyHitWeaponPowerupServer;
	struct VehicleSetWheelLockState;
	struct VehicleNotifyServerAddPassiveBoostAction;
	struct VehicleNotifyServerRemovePassiveBoostAction;
}

/**
 * Physics component for vehicles.
 */
class HavokVehiclePhysicsComponent : public PhysicsComponent {
public:
	void OnPhysicsReady() override { SendPhysicsComponentReady(false); }
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::HAVOK_VEHICLE_PHYSICS;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	HavokVehiclePhysicsComponent(Entity* parentEntity, const int32_t componentID);

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	// A vehicle physics value as the client builds the car: the VehiclePhysics row's column (havokStat, e.g.
	// fImaginationTankSize) plus, for each VehicleStatMap row naming it, the car's racing stat total (asked of the object
	// with GetRacingStatModifiers) times HavokChangePerModuleStat
	float GetVehicleStat(const std::string& havokStat) const;

	/**
	 * Sets the velocity
	 * @param vel the new velocity
	 */
	void SetVelocity(const NiPoint3& vel);

	/**
	 * Gets the velocity
	 * @return the velocity
	 */
	const NiPoint3& GetVelocity() const { return m_Velocity; }

	/**
	 * Sets the angular velocity
	 * @param vel the new angular velocity
	 */
	void SetAngularVelocity(const NiPoint3& vel);

	/**
	 * Gets the angular velocity
	 * @return the angular velocity
	 */
	const NiPoint3& GetAngularVelocity() const { return m_AngularVelocity; }

	/**
	 * Sets whether the vehicle is on the ground
	 * @param val whether the vehicle is on the ground
	 */
	void SetIsOnGround(bool val);

	/**
	 * Gets whether the vehicle is on the ground
	 * @return whether the vehicle is on the ground
	 */
	const bool GetIsOnGround() const { return m_IsOnGround; }

	/**
	 * Gets whether the vehicle is on rail
	 * @return whether the vehicle is on rail
	 */
	void SetIsOnRail(bool val);

	/**
	 * Gets whether the vehicle is on rail
	 * @return whether the vehicle is on rail
	 */
	const bool GetIsOnRail() const { return m_IsOnRail; }

	void SetRemoteInputInfo(const RemoteInputInfo&);

	/**
	 * The driver's client says where the vehicle is: its position, rotation, ground and rail flags, velocities and
	 * the remote input, with the driver's ping
	 */
	void ProcessPositionUpdate(const PositionUpdate& update, float ping);

	/**
	 * The driver's ping (the lowest the connection has measured, as live wrote it: one value for most of a race)
	 */
	void SetRemoteInputPing(const float ping) { m_RemoteInputPing = ping; }

	// The client of the player driving the vehicle tells the server it drove through an imagination pickup of the
	// race track: only the player that drives the vehicle can report for it. The driver gets the imagination
	// power-up, and the pickup is used up.
	bool MsgVehicleNotifyHitImaginationServer(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyHitImaginationServer>& event);
	// A racer smashed something (the driver's racing smashable count and smash missions). Power-ups are counted by
	// the object's own script, wrecks and finishes by the racing control, so those types change nothing here.
	bool MsgRacingPlayerEvent(GameMessages::RacingPlayerEvent& msg);

	// The driver's client tells the server it drove through a weapon pickup of the race track (same checks as an
	// imagination pickup). The pickup's weapon skill (ObjectSkills cast type 6, or what its script answers to
	// VehicleGetWeaponPowerupStats) becomes the vehicle's temporary skill for the casts or seconds the pickup's script
	// answers, and the pickup is used up.
	bool MsgVehicleNotifyHitWeaponPowerupServer(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyHitWeaponPowerupServer>& event);

	// The skill a vehicle weapon pickup gives (its ObjectSkills row with cast type 6); 0 when it gives none
	static uint32_t GetWeaponPowerupSkill(LOT pickupLot);

	// The driver's client tells the server about its wheels and boosts. Live answered none of them; the wheel lock it
	// wrote in the vehicle's updates for the other clients.
	bool MsgVehicleSetWheelLockState(GameMessages::NetGameMsgEvent<GameMessages::VehicleSetWheelLockState>& event);

	/**
	 * Sets the wheel lock (and its extra friction) written in the vehicle's updates
	 */
	void SetWheelLock(bool locked, bool extraFriction);
	bool MsgVehicleNotifyServerAddPassiveBoostAction(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyServerAddPassiveBoostAction>& event);
	bool MsgVehicleNotifyServerRemovePassiveBoostAction(GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyServerRemovePassiveBoostAction>& event);

private:
	// Whether a pickup report for this vehicle may be taken: from the vehicle's driver (or the server itself), in a
	// race, for an object of the track (logged when not)
	bool TakesPickup(const Entity& pickup, const SystemAddress& sysAddr, bool fromClient) const;

	// Who a pickup credits: the vehicle's driver (nullptr when nobody drives it), or the object itself when it is not
	// a possessable
	Entity* GetDriver() const;

	// The ObjectSkills cast type of the skill a vehicle weapon pickup gives (only TEST CAR POWERUP and TEST CAR
	// LANDMINE POWERUP have it)
	static constexpr uint32_t WEAPON_POWERUP_CAST_ON_TYPE = 6;

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);
	bool MsgGetIsOnRail(GameMessages::GetIsOnRail& msg);

	NiPoint3 m_Velocity;
	NiPoint3 m_AngularVelocity;

	bool m_IsOnGround;
	bool m_IsOnRail;

	float m_SoftUpdate = 0;
	uint32_t m_EndBehavior;
	RemoteInputInfo m_RemoteInputInfo;
	float m_RemoteInputPing = 0.0f;
	bool m_WheelLocked = false;
	bool m_WheelLockExtraFriction = true;
};
