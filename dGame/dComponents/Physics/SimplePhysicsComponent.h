/*
 * Darkflame Universe
 * Copyright 2018
 */

#ifndef SIMPLEPHYSICSCOMPONENT_H
#define SIMPLEPHYSICSCOMPONENT_H

#include "dCommonVars.h"
#include "RakNetTypes.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"
#include "PhysicsComponent.h"
#include "eReplicaComponentType.h"
#include "dNavMesh.h"
#include "PhysicsFootprints.h"

#include <span>
#include <vector>

struct ObjectLoadState;

class Entity;

enum class eClimbableType : int32_t {
	CLIMBABLE_TYPE_NOT = 0,
	CLIMBABLE_TYPE_LADDER,
	CLIMBABLE_TYPE_WALL,
	CLIMBABLE_TYPE_WALL_STICK
};

namespace GameMessages {
	struct SetAngularVelocity;
	struct GetAngularVelocity;
}


/**
 * Component that serializes locations of entities to the client
 */
class SimplePhysicsComponent : public PhysicsComponent {
public:
	void OnPhysicsReady() override { SendPhysicsComponentReady(false); }
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SIMPLE_PHYSICS;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	// Havok motion types the client reads as the physics motion state
	static constexpr uint32_t MOTION_TYPE_DYNAMIC = 1;
	static constexpr uint32_t MOTION_TYPE_KEYFRAMED = 4;
	static constexpr uint32_t MOTION_TYPE_FIXED = 5;

	SimplePhysicsComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;
	// A fixed solid object spawned at run time cuts its footprint out of the navmesh while it stands
	void Startup() override;
	~SimplePhysicsComponent() override;

	/**
	 * Whether this object is a blocker the navmesh doesn't have: fixed, spawned at run time (not placed in a scene
	 * or made by a spawner, which the navmesh is built with), and not a smashable, moving platform, quick build or
	 * walker (those cut it themselves or not at all).
	 */
	[[nodiscard]] static bool IsSpawnedBlocker(const Entity& entity, uint32_t motionState);
	// The navmesh obstacle it stands as (0: none)
	uint32_t GetNavmeshObstacle() const { return m_NavmeshObstacle; }

	void Run(const float deltaTime) override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Returns the velocity of this entity
	 * @return the velocity of this entity
	 */
	const NiPoint3& GetVelocity() { return m_Velocity; }

	/**
	 * Sets the velocity of this entity
	 * @param value the velocity to set
	 */
	void SetVelocity(const NiPoint3& value) { m_Velocity = value; m_DirtyVelocity = true; }

	/**
	 * Returns the angular velocity of this entity
	 * @return the angular velocity of this entity
	 */
	const NiPoint3& GetAngularVelocity() { return m_AngularVelocity; }

	/**
	 * Sets the angular velocity of this entity
	 * @param value the angular velocity to set
	 */
	void SetAngularVelocity(const NiPoint3& value) { m_AngularVelocity = value; m_DirtyVelocity = true; }

	bool OnSetAngularVelocity(GameMessages::SetAngularVelocity& setAngVel);
	bool OnGetAngularVelocity(GameMessages::GetAngularVelocity& getAngVel);

	/**
	 * Returns the physics motion state
	 * @return the physics motion state
	 */
	uint32_t GetPhysicsMotionState() const;

	/**
	 * Sets the physics motion state
	 * @param value the motion state to set
	 */
	void SetPhysicsMotionState(uint32_t value);

	/**
	 * Returns the ClimbableType of this entity
	 * @return the ClimbableType of this entity
	 */
	const eClimbableType& GetClimabbleType() { return m_ClimbableType; }

	/**
	 * Sets the ClimbableType of this entity
	 * @param value the ClimbableType to set
	 */
	void SetClimbableType(const eClimbableType& value) { m_ClimbableType = value; }

	/**
	 * The navmesh under this object, for objects that open, close or come and go: doors, gates, quick builds and
	 * moving platforms. Where the object is solid and stands still, the ground it stands on closes to the server's
	 * movers; the polygons on top of it (a bridge's deck, a platform's floor, found where it stands at load, as the
	 * navmesh was made) are open only while it is there.
	 * The first call starts it; the object's shape is its physics asset's (PhysicsFootprints), so an asset without one
	 * changes nothing.
	 */
	// The object is there and solid: a quick build that is built (default: solid)
	void SetNavmeshSolid(bool solid);
	// The object stands still where it is: a moving platform not moving (default: at rest)
	void SetNavmeshAtRest(bool atRest);
	// The polygons the object closes (blocked) and holds up (surface) now
	const std::vector<dNavPolyRef>& GetNavmeshBlockedPolys() const { return m_NavBlocked; }
	const std::vector<dNavPolyRef>& GetNavmeshSurfacePolys() const { return m_NavSurface; }
	bool IsNavmeshSupporting() const { return m_NavSupporting; }

private:
	// Brings the polygons up to the object's state and place
	void UpdateNavmesh();
	// Gives back every polygon change this object made
	void ReleaseNavmesh();

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	/**
	 * The current velocity of the entity
	 */
	NiPoint3 m_Velocity = NiPoint3Constant::ZERO;

	/**
	 * The current angular velocity of the entity
	 */
	NiPoint3 m_AngularVelocity = NiPoint3Constant::ZERO;

	/**
	 * Whether or not the velocity has changed
	 */
	bool m_DirtyVelocity = true;

	/**
	 * The current physics motion state
	 */
	uint32_t m_PhysicsMotionState = MOTION_TYPE_FIXED;

	// The navmesh obstacle a spawned blocker stands as (IsSpawnedBlocker)
	uint32_t m_NavmeshObstacle = 0;

	bool m_DirtyPhysicsMotionState = true;

	/**
	 * Whether or not the entity is climbable
	 */
	eClimbableType m_ClimbableType = eClimbableType::CLIMBABLE_TYPE_NOT;

	// The navmesh under the object (SetNavmeshSolid, SetNavmeshAtRest)
	bool m_NavStarted = false;
	bool m_NavSolid = true;
	bool m_NavAtRest = true;
	// The navmesh the polygons are on (dNavMesh::GetId)
	uint32_t m_NavMeshId = 0;
	// Its shape, from its physics asset
	std::span<const PhysicsFootprints::Shape> m_NavShapes;
	// The polygons it holds up, from where it stood at load, and whether it holds them up now
	std::vector<dNavPolyRef> m_NavSurface;
	NiPoint3 m_NavSurfacePosition{};
	NiQuaternion m_NavSurfaceRotation = QuatUtils::IDENTITY;
	bool m_NavSupporting = false;
	// The polygons it closes, and where it stood when they were found (placed: found for that place)
	std::vector<dNavPolyRef> m_NavBlocked;
	bool m_NavBlockedPlaced = false;
	NiPoint3 m_NavBlockedPosition{};
	NiQuaternion m_NavBlockedRotation = QuatUtils::IDENTITY;
};

#endif // SIMPLEPHYSICSCOMPONENT_H
