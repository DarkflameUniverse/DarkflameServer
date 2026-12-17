/*
 * Darkflame Universe
 * Copyright 2018
 */

#include "SimplePhysicsComponent.h"
#include "BitStream.h"
#include "Game.h"
#include "Logger.h"
#include "dpWorld.h"
#include "CDClientManager.h"
#include "CDPhysicsComponentTable.h"

#include "Entity.h"
#include "StringifiedEnum.h"
#include "Amf3.h"
#include "GameMessages.h"
#include "ObjectLoadState.h"
#include "PhantomPhysicsComponent.h"
#include "PhysicsFootprints.h"
#include "CDComponentsRegistryTable.h"
#include "dNavMesh.h"

SimplePhysicsComponent::SimplePhysicsComponent(Entity* parent, const int32_t componentID) : PhysicsComponent(parent, componentID) {
	RegisterMsg(&SimplePhysicsComponent::OnGetAngularVelocity);
	RegisterMsg(&SimplePhysicsComponent::OnSetAngularVelocity);
	RegisterMsg(&SimplePhysicsComponent::OnGetObjectReportInfo);

	m_Position = m_Parent->GetDefaultPosition();
	m_Rotation = m_Parent->GetDefaultRotation();
}

// After the physics config: climbable type, motion type and the blocker
void SimplePhysicsComponent::LoadConfigData() {
	PhysicsComponent::LoadConfigData();

	const auto& climbable_type = m_Parent->GetVar<std::u16string>(u"climbable");
	if (climbable_type == u"wall") {
		SetClimbableType(eClimbableType::CLIMBABLE_TYPE_WALL);
	} else if (climbable_type == u"ladder") {
		SetClimbableType(eClimbableType::CLIMBABLE_TYPE_LADDER);
	} else if (climbable_type == u"wallstick") {
		SetClimbableType(eClimbableType::CLIMBABLE_TYPE_WALL_STICK);
	} else {
		SetClimbableType(eClimbableType::CLIMBABLE_TYPE_NOT);
	}
	// Without a motionType the object is fixed (live: Fixed on 38,970 of 40,786 constructions, never the invalid 0)
	if (m_Parent->HasVar(u"motionType")) m_PhysicsMotionState = m_Parent->GetVarAs<uint32_t>(u"motionType");

	// A fixed solid object can be a wall enemies walk into (an enemy only blocker, or a navmesh carver)
	if (m_PhysicsMotionState == MOTION_TYPE_FIXED) RegisterMovementBlocker(eReplicaComponentType::SIMPLE_PHYSICS, true, m_Parent->GetDefaultScale());
}

SimplePhysicsComponent::~SimplePhysicsComponent() {
	ReleaseNavmesh();
	RemoveNavmeshObstacle(m_NavmeshObstacle);
}

void SimplePhysicsComponent::SetNavmeshSolid(const bool solid) {
	if (m_NavStarted && m_NavSolid == solid) return;
	m_NavSolid = solid;
	UpdateNavmesh();
}

void SimplePhysicsComponent::SetNavmeshAtRest(const bool atRest) {
	// Called every frame by a moving platform: only a change, or a platform put somewhere else while still, does work
	if (m_NavStarted && m_NavAtRest == atRest && (!atRest || !m_NavBlockedPlaced || (m_NavBlockedPosition == m_Position && m_NavBlockedRotation == m_Rotation))) return;
	m_NavAtRest = atRest;
	UpdateNavmesh();
}

void SimplePhysicsComponent::UpdateNavmesh() {
	auto* const navMesh = dpWorld::GetNavMesh();
	if (!navMesh || !navMesh->IsNavmeshLoaded()) return;

	if (!m_NavStarted || m_NavMeshId != navMesh->GetId()) {
		// Polygons found on another navmesh are not this one's
		m_NavStarted = true;
		m_NavMeshId = navMesh->GetId();
		m_NavSurface.clear();
		m_NavBlocked.clear();
		m_NavBlockedPlaced = false;
		m_NavSupporting = false;
		m_NavShapes = {};

		const auto componentID = CDClientManager::GetTable<CDComponentsRegistryTable>()->GetByIDAndType(m_Parent->GetLOT(), eReplicaComponentType::SIMPLE_PHYSICS);
		if (const auto* const info = CDClientManager::GetTable<CDPhysicsComponentTable>()->GetByID(componentID)) {
			m_NavShapes = PhysicsFootprints::Get(info->physicsAsset);
		}
		if (m_NavShapes.empty()) return;

		// What it holds up is what the navmesh has on top of it where it was placed
		m_NavSurface = navMesh->FindFootprintPolys(PhysicsFootprints::Place(m_NavShapes, m_Position, m_Rotation, m_Parent->GetDefaultScale())).surface;
		m_NavSurfacePosition = m_Position;
		m_NavSurfaceRotation = m_Rotation;
		navMesh->AddPolySurface(m_NavSurface);
		if (!m_NavSurface.empty()) LOG_DEBUG("%llu (LOT %i) holds up %u navmesh polygons", m_Parent->GetObjectID(), m_Parent->GetLOT(), static_cast<uint32_t>(m_NavSurface.size()));
	}
	if (m_NavShapes.empty()) return;

	const bool solid = m_NavSolid && m_NavAtRest;
	const bool moved = m_Position != m_NavSurfacePosition || m_Rotation != m_NavSurfaceRotation;
	const bool supporting = solid && !moved;
	if (supporting != m_NavSupporting) {
		if (supporting) navMesh->AddPolySupport(m_NavSurface);
		else navMesh->RemovePolySupport(m_NavSurface);
		m_NavSupporting = supporting;
	}

	const bool blockedHere = m_NavBlockedPosition == m_Position && m_NavBlockedRotation == m_Rotation;
	if (m_NavBlockedPlaced && (!solid || !blockedHere)) {
		navMesh->RemovePolyBlocker(m_NavBlocked);
		m_NavBlocked.clear();
		m_NavBlockedPlaced = false;
	}
	if (solid && !m_NavBlockedPlaced) {
		// The shape where the object is now
		m_NavBlocked = navMesh->FindFootprintPolys(PhysicsFootprints::Place(m_NavShapes, m_Position, m_Rotation, m_Parent->GetDefaultScale())).blocked;
		m_NavBlockedPosition = m_Position;
		m_NavBlockedRotation = m_Rotation;
		m_NavBlockedPlaced = true;
		navMesh->AddPolyBlocker(m_NavBlocked);
	}
}

void SimplePhysicsComponent::ReleaseNavmesh() {
	if (!m_NavStarted) return;
	auto* const navMesh = dpWorld::GetNavMesh();
	if (navMesh && navMesh->GetId() == m_NavMeshId) {
		navMesh->RemovePolyBlocker(m_NavBlocked);
		if (m_NavSupporting) navMesh->RemovePolySupport(m_NavSurface);
		navMesh->RemovePolySurface(m_NavSurface);
	}
	m_NavBlocked.clear();
	m_NavBlockedPlaced = false;
	m_NavSurface.clear();
	m_NavSupporting = false;
}

bool SimplePhysicsComponent::IsSpawnedBlocker(const Entity& entity, const uint32_t motionState) {
	if (motionState != MOTION_TYPE_FIXED || entity.IsPlayer()) return false;
	if (entity.GetSpawner() || entity.IsSceneObject() || entity.GetScene() != -1) return false;
	for (const auto type : { eReplicaComponentType::DESTROYABLE, eReplicaComponentType::CONTROLLABLE_PHYSICS, eReplicaComponentType::MOVEMENT_AI, eReplicaComponentType::MOVING_PLATFORM, eReplicaComponentType::QUICK_BUILD }) {
		if (entity.HasComponent(type)) return false;
	}
	return true;
}

void SimplePhysicsComponent::Startup() {
	if (IsSpawnedBlocker(*m_Parent, m_PhysicsMotionState)) m_NavmeshObstacle = AddNavmeshObstacle(*m_Parent, m_Position, m_Rotation);
}

void SimplePhysicsComponent::Run(const float deltaTime) {
	if (m_Velocity == NiPoint3Constant::ZERO) return;
	m_Position += m_Velocity * deltaTime;
	m_DirtyPosition = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void SimplePhysicsComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (bIsInitialUpdate) {
		outBitStream.Write(m_ClimbableType != eClimbableType::CLIMBABLE_TYPE_NOT);
		outBitStream.Write(m_ClimbableType);
	}

	// Live left the velocity out of a fixed object's construction and wrote it for keyframed and dynamic ones.
	const bool writeVelocity = bIsInitialUpdate
		? m_PhysicsMotionState != MOTION_TYPE_FIXED || m_Velocity != NiPoint3Constant::ZERO || m_AngularVelocity != NiPoint3Constant::ZERO
		: m_DirtyVelocity;
	outBitStream.Write(writeVelocity);
	if (writeVelocity) {
		outBitStream.Write(m_Velocity);
		outBitStream.Write(m_AngularVelocity);
	}
	// A construction goes to the one client the object came into range of; the others still need the change
	if (writeVelocity && !bIsInitialUpdate) m_DirtyVelocity = false;

	// Physics motion state
	outBitStream.Write(m_DirtyPhysicsMotionState || bIsInitialUpdate);
	if (m_DirtyPhysicsMotionState || bIsInitialUpdate) {
		outBitStream.Write<uint32_t>(m_PhysicsMotionState);
		if (!bIsInitialUpdate) m_DirtyPhysicsMotionState = false;
	}
	PhysicsComponent::Serialize(outBitStream, bIsInitialUpdate);
}

uint32_t SimplePhysicsComponent::GetPhysicsMotionState() const {
	return m_PhysicsMotionState;
}

void SimplePhysicsComponent::SetPhysicsMotionState(uint32_t value) {
	m_DirtyPhysicsMotionState = m_PhysicsMotionState != value;
	m_PhysicsMotionState = value;
}

bool SimplePhysicsComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	PhysicsComponent::OnGetObjectReportInfo(reportInfo);
	auto& info = reportInfo.subCategory->PushDebug("Simple Physics Info");
	info.PushDebug("Velocity").PushDebug(m_Velocity);
	info.PushDebug("Angular Velocity").PushDebug(m_AngularVelocity);
	info.PushDebug<AMFIntValue>("Physics Motion State") = m_PhysicsMotionState;
	info.PushDebug<AMFStringValue>("Climbable Type") = StringifiedEnum::ToString(m_ClimbableType).data();
	return true;
}

void SimplePhysicsComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto simplePhysicsComponentID = state.GetComponentID(eReplicaComponentType::SIMPLE_PHYSICS);
	if (state.hasModelBehaviors) {
		// LWOSimplePhysicsComponent::Allocator: left to the model case
		if (simplePhysicsComponentID > 0) state.modelPhysicsComponentID = simplePhysicsComponentID;
	} else if (simplePhysicsComponentID > 0) {
		// state.markedAsPhantom makes its simple physics phantom physics (with the simple physics row)
		if (state.markedAsPhantom) entity.AddComponent<PhantomPhysicsComponent>(simplePhysicsComponentID)->SetPhysicsEffectActive(false);
		else entity.AddComponent<SimplePhysicsComponent>(simplePhysicsComponentID);
	}
}

bool SimplePhysicsComponent::OnSetAngularVelocity(GameMessages::SetAngularVelocity& setAngVel) {
	m_DirtyVelocity |= setAngVel.bForceFlagDirty || (m_AngularVelocity != setAngVel.angVelocity);
	m_AngularVelocity = setAngVel.angVelocity;
	LOG_DEBUG("Angular velocity is now %f %f %f", m_AngularVelocity.x, m_AngularVelocity.y, m_AngularVelocity.z);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool SimplePhysicsComponent::OnGetAngularVelocity(GameMessages::GetAngularVelocity& getAngVel) {
	getAngVel.angVelocity = m_AngularVelocity;
	return true;
}
