#include "ProjectilePhysicsComponent.h"

#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "NiQuaternion.h"

ProjectilePhysicsComponent::ProjectilePhysicsComponent(Entity* parent, const int32_t componentID) : PhysicsComponent(parent, componentID) {
	m_Position = m_Parent->GetDefaultPosition();
	m_Rotation = m_Parent->GetDefaultRotation();
	RegisterMsg(&ProjectilePhysicsComponent::MsgSetProjectileParams);
}

void ProjectilePhysicsComponent::LoadConfigData() {
	PhysicsComponent::LoadConfigData();
	if (m_Parent->HasVar(u"projectile_tracking_radius")) m_TrackingRadius = m_Parent->GetVar<float>(u"projectile_tracking_radius");
}

void ProjectilePhysicsComponent::Serialize(RakNet::BitStream& outBitStream, const bool isConstruction) {
	const bool dirty = m_Dirty || m_DirtyPosition || isConstruction;
	outBitStream.Write(dirty);
	if (!dirty) return;
	const auto& position = m_Position;
	const auto& rotation = m_Rotation;
	const auto writePoint = [&outBitStream](const NiPoint3& point) {
		outBitStream.Write(point.x);
		outBitStream.Write(point.y);
		outBitStream.Write(point.z);
	};
	writePoint(position);
	outBitStream.Write(rotation.x);
	outBitStream.Write(rotation.y);
	outBitStream.Write(rotation.z);
	outBitStream.Write(rotation.w);
	outBitStream.Write(m_Owner);
	outBitStream.Write(m_ProjectileType);
	writePoint(m_Velocity);
	writePoint(position);
	writePoint(m_Velocity);
	outBitStream.Write(m_Target);
	if (m_Target != LWOOBJID_EMPTY) outBitStream.Write(m_TrackingRadius);
	if (!isConstruction) {
		m_Dirty = false;
		m_DirtyPosition = false;
	}
}

void ProjectilePhysicsComponent::SetTarget(const LWOOBJID target, const float trackingRadius) {
	m_Target = target;
	m_TrackingRadius = trackingRadius;
	m_Dirty = true;
}

bool ProjectilePhysicsComponent::MsgSetProjectileParams(GameMessages::SetProjectileParams& msg) {
	m_Owner = msg.owner;
	m_LifeTime = msg.fLifeTime;
	m_ProjectileType = msg.iProjectileType;
	m_Velocity = msg.initVel;
	if (msg.bOrientToVelocity && m_Velocity != NiPoint3Constant::ZERO) {
		SetRotation(QuatUtils::LookAtUnlocked(NiPoint3Constant::ZERO, m_Velocity));
	}
	m_Dirty = true;
	if (m_LifeTime > 0.0f) {
		const auto self = m_Parent->GetObjectID();
		m_Parent->AddCallbackTimer(m_LifeTime, [self] {
			if (auto* const projectile = Game::entityManager->GetEntity(self)) Game::entityManager->ScheduleForKill(projectile);
		});
	}
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}
