/*
 * Darkflame Universe
 * Copyright 2023
 */

#ifndef MOVEMENTAICOMPONENT_H
#define MOVEMENTAICOMPONENT_H

#include "BitStream.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "Game.h"
#include "Logger.h"
#include "Component.h"
#include "eReplicaComponentType.h"
#include "Zone.h"
#include "dpKnockback.h"
#include <functional>
#include <optional>
#include <vector>

struct ObjectLoadState;

namespace GameMessages {
	struct StopPathing;
	struct FollowWaypoints;
	struct SetPathingSpeed;
	struct SetCurrentPath;
	struct ContinueWaypoints;
	struct StopMoving;
	struct GoTo;
	struct FollowTarget;
	struct SetTetherPoint;
}

class ControllablePhysicsComponent;
class dNavMesh;
class BaseCombatAIComponent;

struct Path;

/**
 * Information that describes the different variables used to make an entity move around
 */
struct MovementAIInfo {
	std::string movementType;

	/**
	 * The radius that the entity can wander in
	 */
	float wanderRadius{};

	/**
	 * The speed at which the entity wanders
	 */
	float wanderSpeed{};

	/**
	 * The percent chance to move each time the wander timer runs out
	 */
	float wanderChance{};

	/**
	 * The min amount of delay before wandering
	 */
	float wanderDelayMin{};

	/**
	 * The max amount of delay before wandering
	 */
	float wanderDelayMax{};
};

/**
 * Component that handles the movement settings of an entity. Not to be confused with the BaseCombatAI component that
 * actually handles attackig and following enemy entities.
 */
class MovementAIComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::MOVEMENT_AI;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	MovementAIComponent(Entity* parentEntity, const int32_t componentID, MovementAIInfo info);
	~MovementAIComponent() override;

	void LoadDataFromTemplate() override;
	void LoadConfigData() override;

	// Follows a level path from one of its waypoints on (PathFollowWaypointsHelper::SetCurrentPath heads for
	// that waypoint first)
	void SetPath(const std::string pathName, uint32_t startWaypoint = 0);
	void SetPath(const Path* path, uint32_t startWaypoint = 0);

	void Run(float deltaTime) override;

	/**
	 * Returns the basic settings that this entity uses to move around
	 * @return the basic settings that this entity uses to move around
	 */
	const MovementAIInfo& GetInfo() const;

	// The wander settings a script overrides (the Lua AI's Set table: wanderRadius, WanderSpeed, WanderChance,
	// WanderDelayMin and WanderDelayMax), used as given
	void SetWanderRadius(const float value) { m_Info.wanderRadius = value; }
	void SetWanderSpeed(const float value) { m_Info.wanderSpeed = value; }
	void SetWanderChance(const float value) { m_Info.wanderChance = value; }
	void SetWanderDelay(const float min, const float max) { m_Info.wanderDelayMin = min; m_Info.wanderDelayMax = max; }

	/**
	 * Set a destination point for the entity to move towards
	 * @param value the destination point to move towards
	 */
	void SetDestination(const NiPoint3 value);

	/**
	 * Returns the current rotation this entity is moving towards
	 * @return the current rotation this entity is moving towards
	 */
	NiPoint3 GetDestination() const;

	/**
	 * Sets the max speed at which this entity may run
	 * @param value the speed value to set
	 */
	void SetMaxSpeed(float value);

	/**
	 * Sets how fast the entity will accelerate when not running at full speed
	 * @param value the acceleration to set
	 */
	void SetAcceleration(float value) { m_Acceleration = value; };

	/**
	 * Returns the current speed at which this entity accelerates when not running at full speed
	 * @return the current speed at which this entity accelerates when not running at full speed
	 */
	float GetAcceleration() const { return m_Acceleration; };

	/**
	 * Sets the halting distance (the distance at which we consider the target to be reached)
	 * @param value the halting distance to set
	 */
	void SetHaltDistance(float value) { m_HaltDistance = value; }

	/**
	 * Returns the current halting distance (the distance at which we consider the target to be reached)
	 * @return the current halting distance
	 */
	float GetHaltDistance() const { return m_HaltDistance; }

	/**
	 * Sets the speed the entity is currently running at
	 * @param value the speed value to set
	 */
	void SetCurrentSpeed(float value) { m_CurrentSpeed = value; }

	/**
	 * Returns the speed the entity is currently running at
	 * @return the speed the entity is currently running at
	 */
	float GetCurrentSpeed() const { return m_CurrentSpeed; }

	/**
	 * Locks the rotation of this entity in place, depending on the argument
	 * @param value if true, the entity will be rotationally locked
	 */
	void SetLockRotation(bool value) { m_LockRotation = value; }

	/**
	 * Returns whether this entity is currently rotationally locked
	 * @return true if the entity is rotationally locked, false otherwise
	 */
	bool GetLockRotation() const { return m_LockRotation; };

	/**
	 * Attempts to update the waypoint index, making the entity move to the next waypoint
	 * @return true if the waypoint could be increased, false if the entity is at the last waypoint already
	 */
	bool AdvanceWaypointIndex();

	/**
	 * Returns the waypoint the entity is currently moving towards
	 * @return the waypoint the entity is currently moving towards
	 */
	NiPoint3 GetCurrentWaypoint() const;

	/**
	 * Returns the waypoint this entity is supposed to move towards next
	 * @return the waypoint this entity is supposed to move towards next
	 */
	NiPoint3 GetNextWaypoint() const { return m_NextWaypoint; }

	/**
	 * Returns the approximate current location of the entity, including y coordinates
	 * @return the approximate current location of the entity
	 */
	NiPoint3 ApproximateLocation() const;

	/**
	 * Teleports this entity to a position. If the distance between the provided point and the y it should have
	 * according to map data, this will not succeed (to avoid teleporting entities into the sky).
	 * @param point the point to teleport to
	 * @return true if the warp was successful, false otherwise
	 */
	bool Warp(const NiPoint3& point);

	/**
	 * Returns if the entity is at its final waypoint
	 * @return if the entity is at its final waypoint
	 */
	bool AtFinalWaypoint() const { return m_AtFinalWaypoint; }

	/**
	 * Calls back at each waypoint of the path the entity follows, with the waypoint's number (what the Arrived game
	 * message tells an object's script)
	 */
	void AddWaypointReachedCallback(const std::function<void(uint32_t)>& callback) { m_WaypointReachedCallbacks.push_back(callback); }

	/**
	 * The ContinueWaypoints game message: a waypoint with any actions holds the object there until this (from anyone;
	 * a second one does nothing)
	 */
	void ContinueWaypoints();

	// Waiting at a waypoint with actions for ContinueWaypoints
	bool IsWaitingAtWaypoint() const { return m_WaypointPaused; }

	/**
	 * Runs one waypoint action as the client's LWOMovementAIComponent does (ArrivedAtWaypointLogic), for the waypoint
	 * last reached
	 * @return true to go on with the next action (CONTINUE), false to wait for the action delay first (PAUSE)
	 */
	bool RunWaypointAction(const std::string& name, const std::string& value);

	// The object's script runs the waypoint actions and sends ContinueWaypoints itself (the Lua AI)
	void SetScriptRunsWaypointActions(const bool value) { m_ScriptRunsWaypointActions = value; }
	bool GetScriptRunsWaypointActions() const { return m_ScriptRunsWaypointActions; }

	// What a waypoint's actions wait for before the next one runs
	float GetWaypointActionDelay() const { return m_ActionDelay; }

	// The bounce action's wait (LWOMovementAIComponent::ProcessBounceAction)
	static constexpr float BOUNCE_ACTION_DELAY = 5.0f;
	// The delete actions delete the object this long after (LWODeleteObject posted with 1 s)
	static constexpr float DELETE_ACTION_DELAY = 1.0f;
	// The proximity the removeNPC action deletes its faction's objects from
	static constexpr const char* KILL_OBJECTS_PROXIMITY = "KillOBJS";

	/**
	 * Renders the entity stationary
	 */
	void Stop();

	// A script's StopPathing: Stop()
	bool MsgStopPathing(GameMessages::StopPathing& msg);

	// A script's FollowWaypoints: bPaused pauses; bUseNewPath goes on newPathName from newStartingPoint; otherwise a
	// paused object resumes, and one at the end of its path starts its attached path again
	bool MsgFollowWaypoints(GameMessages::FollowWaypoints& msg);
	// A script's SetPathingSpeed: the speed it walks at, absolute
	bool MsgSetPathingSpeed(GameMessages::SetPathingSpeed& msg);

	// A script puts the AI on another level path (bReverse is not read)
	bool MsgSetCurrentPath(GameMessages::SetCurrentPath& msg);
	// A script's ContinueWaypoints: ContinueWaypoints()
	bool MsgContinueWaypoints(GameMessages::ContinueWaypoints& msg);
	// A script's StopMoving: Stop()
	bool MsgStopMoving(GameMessages::StopMoving& msg);
	// A script's GoTo and FollowTarget; their Arrived or Cancelled go to the object's scripts
	bool MsgGoTo(GameMessages::GoTo& msg);
	bool MsgFollowTarget(GameMessages::FollowTarget& msg);
	// The GoTo or FollowTarget a script gave ("" for none)
	const std::string& GetScriptMover() const { return m_ScriptMover; }
	// A script's SetTetherPoint: the point and radius a follow is checked against (never cleared)
	bool MsgSetTetherPoint(GameMessages::SetTetherPoint& msg);
	// Within the tether: always for a radius of 2 or less, else closer to the point than the radius
	bool IsWithinTether() const;
	const NiPoint3& GetTetherPoint() const { return m_TetherPoint; }
	float GetTetherRadius() const { return m_TetherRadius; }

	/**
	 * Stops the current movement and moves the entity to a certain point. Will continue until it's close enough,
	 * after which its AI is enabled again.
	 * @param point the point to move towards
	 */
	void PullToPoint(const NiPoint3& point);

	/**
	 * Sets a path to follow for the AI
	 * @param path the path to follow
	 */
	void SetPath(std::vector<PathWaypoint> path);

	void Pause();

	void Resume();

	NiPoint3 GetVelocity() const;

	/**
	 * Returns the base speed from the DB for a given LOT
	 * @param lot the lot to check for
	 * @return the base speed of the lot
	 */
	static float GetBaseSpeed(LOT lot);

	/**
	 * Returns the total distance remaining along the current path, following the
	 * interpolated waypoints from the entity's current position to the final destination.
	 * @return the total remaining path distance in world units
	 */
	float GetRemainingPathDistance() const;

	bool IsPaused() const { return m_Paused; }

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	bool HasPath() const { return m_Path != nullptr; }
	const Path* GetPath() const { return m_Path; }

	// Follows the target at speed 1 until told otherwise, walking up to it (FollowTarget(target, 0, 1, true))
	void FollowTarget(const LWOOBJID target);

	/**
	 * The FollowTarget game message: walks to the target at the speed (a multiple of the base speed) and stops
	 * within the radius of it; keepFollowing walks after it again each time it gets further than the radius,
	 * otherwise it stops following once it arrives.
	 */
	void FollowTarget(const LWOOBJID target, const float radius, const float speed, const bool keepFollowing);

	LWOOBJID GetFollowedTarget() const { return m_FollowedTarget; }
	float GetFollowRadius() const { return m_FollowRadius; }
	float GetFollowSpeed() const { return m_FollowSpeed; }
	bool GetKeepFollowing() const { return m_KeepFollowing; }

	/**
	 * Knocks this entity back the way the client knocks back the character it controls (the Knockback game
	 * message): a vector longer than dpKnockback::MIN_LAUNCH_SPEED throws it in an arc under the zone's gravity
	 * until it lands on the navmesh, a shorter one moves it by the vector. Pathing waits until it lands.
	 * @param vector the knockback velocity
	 */
	void Knockback(const NiPoint3& vector);

	/**
	 * Returns whether this entity is flying from a knockback
	 */
	bool IsKnockedBack() const { return m_Knockback.IsActive(); }

	// The object's agent in its zone's navmesh crowd (-1: none, it moves alone along its own path)
	int32_t GetCrowdAgent() const { return m_CrowdAgent; }
	// Size of the object's crowd agent: the radius and height of its physics (PhysicsComponent playerRadius and
	// playerHeight, 0.5 and 2 without them)
	static std::pair<float, float> GetCrowdShape(LOT lot);
private:
	// Gives the object an agent in the zone's crowd when there is one and it has none (not while dead, and not
	// again for a while after the navmesh had no room or no spot for it); removes it while the object is dead
	void UpdateCrowdAgent(float deltaTime);
	// Forgets the agent (the crowd is gone, or the object died); a crowd move goes on alone
	void DropCrowdAgent();
	// The crowd's navmesh, when this object has an agent in it
	dNavMesh* GetCrowdNavMesh() const;
	// Hands the walk to m_InterpolatedWaypoints' end to the crowd; false when it can't (it walks alone then)
	bool StartCrowdMove();
	// The speed it walks at: the speed ramp's current speed, the base speed and the speed multiplier
	float GetWalkSpeed(float currentSpeed) const;
	// Takes the agent's position and velocity this frame and tells the clients when their guess is off; true once it
	// arrived (or can get no closer)
	bool StepCrowdMove(float deltaTime);
	void StopCrowdMove();

	/**
	 * Moves the entity along its knockback arc, landing it when it reaches the ground
	 */
	void UpdateKnockback(float deltaTime);

	/**
	 * The height of the ground under a point: the navmesh if the zone has one, else the height the knockback started at
	 */
	float GetGroundHeight(const NiPoint3& point) const;

	// The object reached a waypoint of its path: Arrived for its scripts, then its actions (msgArrived)
	void ArriveAtWaypoint(uint32_t waypointNum);

	// Runs the reached waypoint's actions from the next one on until one pauses; once all have run, ContinueWaypoints
	// (LWOMovementAIComponent::RunWaypointActions)
	void RunWaypointActions();

	// The bounce action: thrown in an arc to the point
	void BounceTo(const NiPoint3& destination, float speed);

	/**
	 * Sets the current position of the entity
	 * @param value the position to set
	 */
	void SetPosition(const NiPoint3& value);

	/**
	 * Sets the current rotation of the entity
	 * @param value the rotation to set
	 */
	void SetRotation(const NiQuaternion& value);

	/**
	 * Sets the current velocity of the entityes
	 * @param value the velocity to set
	 */
	void SetVelocity(const NiPoint3& value);

	/**
	 * Base information regarding the movement information for this entity
	 */
	MovementAIInfo m_Info;

	/**
	 * The point this entity is moving towards
	 */
	NiPoint3 m_NextWaypoint;

	/**
	 * The max speed this entity may move at
	 */
	float m_MaxSpeed;

	/**
	 * The time it will take to reach the next waypoint using the current speed
	 */
	float m_TimeTravelled;

	/**
	 * The path this entity is currently traversing
	 */
	uint32_t m_PathIndex;

	/**
	 * If the entity has reached it last waypoint
	 */
	bool m_AtFinalWaypoint;

	/**
	 * The speed the entity is currently moving at
	 */
	float m_CurrentSpeed;

	/**
	 * The acceleration this entity has when not moving at its top speed yet
	 */
	float m_Acceleration;

	/**
	 * The distance between the current position and the target waypoint to consider it reached (to not ghost into it).
	 */
	float m_HaltDistance;

	/**
	 * The total time it will take to reach the waypoint form its starting point
	 */
	float m_TimeToTravel;

	/**
	 * The base speed this entity has
	 */
	float m_BaseSpeed;

	/**
	 * If the AI is currently turned of (e.g. when teleporting to some location)
	 */
	bool m_PullingToPoint;

	/**
	 * A position that the entity is currently moving towards while being interrupted
	 */
	NiPoint3 m_PullPoint;

	/**
	 * If the entity is currently rotationally locked
	 */
	bool m_LockRotation;

	/**
	 * Optional direct link to the combat AI component of the parent entity
	 */
	BaseCombatAIComponent* m_BaseCombatAI = nullptr;

	/**
	 * The path the entity is currently following
	 */
	std::vector<NiPoint3> m_InterpolatedWaypoints;

	/**
	 * The path from the current position to the destination.
	 */
	std::stack<PathWaypoint> m_CurrentPath;

	const Path* m_Path = nullptr;

	NiPoint3 m_SourcePosition;

	bool m_Paused;

	NiPoint3 m_SavedVelocity;

	bool m_IsBounced{};

	// The number of waypoints that were on the path in the call to SetPath
	uint32_t m_CurrentPathWaypointCount{ 0 };

	// The level path's waypoint the walked waypoints start at
	uint32_t m_CurrentPathStart{ 0 };

	// Held at a waypoint with actions until ContinueWaypoints
	bool m_WaypointPaused{ false };
	// Inside ArriveAtWaypoint: a ContinueWaypoints there goes on once the arrival is done
	bool m_Arriving{ false };
	// Counts the movement orders (SetDestination, Stop): an arrival whose hooks or actions gave another does not go on
	uint32_t m_MoveOrders{ 0 };

	// The waypoint actions being run: the path and waypoint, the next action, and the delay before it
	bool m_ActionsRunning{ false };
	const Path* m_ActionPath{ nullptr };
	uint32_t m_ActionWaypoint{ 0 };
	uint32_t m_NextAction{ 0 };
	float m_ActionDelay{ 0.0f };
	// The last waypoint of a once path: its actions do not send ContinueWaypoints
	bool m_ActionsEndPath{ false };

	bool m_ScriptRunsWaypointActions{ false };

	// Where to after a waypoint's commands: the next waypoint, the path again, or nowhere. False when nothing is
	// left to serialize
	bool ContinuePath();

	std::vector<std::function<void(uint32_t)>> m_WaypointReachedCallbacks;

	LWOOBJID m_FollowedTarget{ LWOOBJID_EMPTY };
	// The GoTo or FollowTarget a script gave, by its pathType ("" for none); the next order cancels it
	std::string m_ScriptMover;
	// Tells the object's scripts the script's mover arrived (or was cancelled), and forgets it
	void EndScriptMover(bool arrived);
	float m_FollowRadius{ 0.0f };
	float m_FollowSpeed{ 1.0f };
	bool m_KeepFollowing{ true };

	// Walks after the followed target again when it is further away than the follow radius
	void ResumeFollow();

	NiPoint3 m_TetherPoint{};
	float m_TetherRadius{};
	// A follow about to walk after its target again: outside the tether the follow is dropped (no Arrived or
	// Cancelled), the object halts and LeftTetherRadius goes to its scripts. True when it was dropped.
	bool LeftTether();

	/**
	 * The knockback this entity is flying through, if any
	 */
	dpKnockback::Arc m_Knockback;

	/**
	 * The height the knockback started at, the ground used when the zone has no navmesh
	 */
	float m_KnockbackStartHeight{};

	/**
	 * A destination set while flying, walked to after landing
	 */
	std::optional<NiPoint3> m_DestinationAfterKnockback;

	// The agent in the zone's crowd, and which crowd it is in (-1: none)
	int32_t m_CrowdAgent{ -1 };
	uint32_t m_CrowdId{ 0 };
	// Waits before trying to add an agent again after the navmesh had no room or no spot for it
	float m_CrowdRetryTimer{ 0.0f };
	// The crowd walks the object to m_CrowdTarget (false: it stands, or moves alone)
	bool m_CrowdMoving{ false };
	NiPoint3 m_CrowdTarget{};
	float m_CrowdSpeed{ 0.0f };
	// The last stretch is walked at full speed straight at the target (the crowd would slow down there)
	bool m_CrowdFinalApproach{ false };
	NiPoint3 m_CrowdApproachDirection{};
	// Hardly moved for a while: as close as it gets
	NiPoint3 m_CrowdProgressPosition{};
	float m_CrowdNoProgressTime{ 0.0f };
	// What the clients last got (they carry the object along that velocity), and how long ago
	NiPoint3 m_CrowdSentPosition{};
	NiPoint3 m_CrowdSentVelocity{};
	float m_CrowdTimeSinceSent{ 0.0f };
	// A new crowd walk: sent as soon as it is up to speed
	bool m_CrowdSendStart{ false };
};

#endif // MOVEMENTAICOMPONENT_H
