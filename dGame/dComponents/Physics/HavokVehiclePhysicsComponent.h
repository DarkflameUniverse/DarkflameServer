#pragma once

#include "BitStream.h"
#include "Entity.h"
#include "PhysicsComponent.h"
#include "eReplicaComponentType.h"
#include "PositionUpdate.h"

struct ObjectLoadState;

namespace GameMessages {
	struct VehicleNotifyHitImaginationServer;
	struct VehicleSetWheelLockState;
	struct VehicleNotifyServerAddPassiveBoostAction;
	struct VehicleNotifyServerRemovePassiveBoostAction;
}

/**
 * Physics component for vehicles.
 */
class HavokVehiclePhysicsComponent : public PhysicsComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::HAVOK_VEHICLE_PHYSICS;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	HavokVehiclePhysicsComponent(Entity* parentEntity, const int32_t componentID);

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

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
	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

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
