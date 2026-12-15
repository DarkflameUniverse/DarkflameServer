#ifndef PROJECTILEPHYSICSCOMPONENT_H
#define PROJECTILEPHYSICSCOMPONENT_H

#include "PhysicsComponent.h"
#include "NiPoint3.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct SetProjectileParams;
}

/**
 * Projectile physics, as the client's projectile physics component makes it from the registry. The server keeps the
 * projectile's owner, type, velocity and target and sends them; the clients fly it themselves (type 1 under gravity,
 * type 2 straight; other types don't move on the client). Like the client's, a physics component with its own
 * position and rotation.
 */
class ProjectilePhysicsComponent final : public PhysicsComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROJECTILE_PHYSICS;
	// The tracking radius without a projectile_tracking_radius config value
	static constexpr float DEFAULT_TRACKING_RADIUS = 5.0f;

	ProjectilePhysicsComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;

	// One dirty flag; under it the position, the rotation (x, y, z, w), owner, type, velocity, then position and
	// velocity again (the client reads both and uses the second), the target, and the tracking radius when there is a
	// target. Behaviour inferred from the client.
	void Serialize(RakNet::BitStream& outBitStream, bool isConstruction) override;

	// A script's SetProjectileParams (server only): owner, lifetime, type and velocity; with bOrientToVelocity the
	// object turns to face the velocity. The server removes a projectile it made once its lifetime is up.
	bool MsgSetProjectileParams(GameMessages::SetProjectileParams& msg);

	LWOOBJID GetOwner() const { return m_Owner; }
	int32_t GetProjectileType() const { return m_ProjectileType; }
	const NiPoint3& GetVelocity() const { return m_Velocity; }
	float GetLifeTime() const { return m_LifeTime; }
	LWOOBJID GetTarget() const { return m_Target; }
	float GetTrackingRadius() const { return m_TrackingRadius; }
	void SetTarget(LWOOBJID target, float trackingRadius);

private:
	LWOOBJID m_Owner{ LWOOBJID_EMPTY };
	int32_t m_ProjectileType{};
	NiPoint3 m_Velocity{};
	float m_LifeTime{};
	LWOOBJID m_Target{ LWOOBJID_EMPTY };
	float m_TrackingRadius{ DEFAULT_TRACKING_RADIUS };
	bool m_Dirty{ true };
};

#endif // PROJECTILEPHYSICSCOMPONENT_H
