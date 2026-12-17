#include "MovementAIComponent.h"
#include "CDClientManager.h"
#include "CDMovementAIComponentTable.h"

#include <utility>
#include <cmath>

#include "ControllablePhysicsComponent.h"
#include "BaseCombatAIComponent.h"
#include "dpCommon.h"
#include "dpWorld.h"
#include "EntityManager.h"
#include "SimplePhysicsComponent.h"
#include "CDClientManager.h"
#include "Game.h"
#include "dZoneManager.h"
#include "Zone.h"

#include "CDComponentsRegistryTable.h"
#include "QuickBuildComponent.h"
#include "CDPhysicsComponentTable.h"
#include "Amf3.h"

#include "dNavMesh.h"
#include "eWaypointCommandType.h"
#include "StringifiedEnum.h"
#include "SkillComponent.h"
#include "GeneralUtils.h"
#include "RenderComponent.h"
#include "InventoryComponent.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "DestroyableComponent.h"
#include "ProximityMonitorComponent.h"
#include "ScriptMessages.h"
#include "EffectsMessages.h"
#include "eKillType.h"
#include "EntityInfo.h"

#include <cstdlib>

namespace {
	/**
	 * Cache of all lots and their respective speeds
	 */
	std::map<LOT, float> m_PhysicsSpeedCache;

	// Half the height of a character: how far a short knockback may drop onto the ground (the client uses its
	// character's height / 2)
	constexpr float KNOCKBACK_MAX_DROP = 2.0f;

	// The client's gravity when WorldConfig has none
	constexpr float DEFAULT_GRAVITY = 9.8f;

	// Each LOT's crowd agent radius and height
	std::map<LOT, std::pair<float, float>> m_CrowdShapeCache;
	constexpr float DEFAULT_CROWD_RADIUS = 0.5f;
	constexpr float DEFAULT_CROWD_HEIGHT = 2.0f;
	// How long an object waits before asking the crowd for an agent again when the navmesh had no room or no spot
	constexpr float CROWD_RETRY_DELAY = 5.0f;
	// A standing object's agent further than this from it (pushed, or the object was moved) is put back on it
	constexpr float CROWD_RESYNC_DISTANCE = 0.1f;

	// The crowd walk: arrived this close to the target (on the ground plane)
	constexpr float CROWD_ARRIVE_DISTANCE = 0.5f;
	// Inside this many agent radii (at least 1 unit) it walks straight at the target at full speed
	constexpr float CROWD_FINAL_APPROACH_RADII = 2.0f;
	// Moved less than this in CROWD_STUCK_TIME: as close as it gets
	constexpr float CROWD_STUCK_DISTANCE = 0.25f;
	constexpr float CROWD_STUCK_TIME = 1.0f;
	// The agent reaches its speed in an eighth of a second
	constexpr float CROWD_ACCELERATION_FACTOR = 8.0f;
	// When the clients are told again: at most every CROWD_SEND_INTERVAL, when their guess (the last position carried
	// along the last velocity) is CROWD_SEND_ERROR off, the speed changed by a fifth or the heading by 15 degrees
	constexpr float CROWD_SEND_INTERVAL = 0.2f;
	constexpr float CROWD_SEND_ERROR = 1.0f;
	constexpr float CROWD_SEND_SPEED_CHANGE = 0.2f;
	constexpr float CROWD_SEND_TURN_COS = 0.9659258f;
	// A new walk is sent once at 90% of its speed, or after a quarter second
	constexpr float CROWD_START_SEND_SPEED = 0.9f;
	constexpr float CROWD_START_SEND_WAIT = 0.25f;

	float Length2D(const NiPoint3& value) {
		return std::sqrt(value.x * value.x + value.z * value.z);
	}

	// The direction from a to b on the ground plane (zero when they are on top of each other)
	NiPoint3 Direction2D(const NiPoint3& from, const NiPoint3& to) {
		NiPoint3 direction{ to.x - from.x, 0.0f, to.z - from.z };
		const float length = Length2D(direction);
		return length > 0.0f ? direction / length : NiPoint3Constant::ZERO;
	}

	float Distance2D(const NiPoint3& a, const NiPoint3& b) {
		const float dx = a.x - b.x;
		const float dz = a.z - b.z;
		return std::sqrt(dx * dx + dz * dz);
	}
}

MovementAIComponent::MovementAIComponent(Entity* parent, const int32_t componentID, MovementAIInfo info) : Component(parent, componentID) {
	m_Info = info;
	m_AtFinalWaypoint = true;

	m_BaseCombatAI = m_Parent->GetComponent<BaseCombatAIComponent>();
	RegisterMsg(&MovementAIComponent::MsgStopPathing);
	RegisterMsg(&MovementAIComponent::MsgFollowWaypoints);
	RegisterMsg(&MovementAIComponent::MsgSetPathingSpeed);
	RegisterMsg(&MovementAIComponent::MsgSetCurrentPath);
	RegisterMsg(&MovementAIComponent::MsgContinueWaypoints);
	RegisterMsg(&MovementAIComponent::MsgStopMoving);
	RegisterMsg(&MovementAIComponent::MsgGoTo);
	RegisterMsg(&MovementAIComponent::MsgFollowTarget);
	RegisterMsg(&MovementAIComponent::MsgSetTetherPoint);

	m_BaseSpeed = GetBaseSpeed(m_Parent->GetLOT());

	m_NextWaypoint = m_Parent->GetPosition();
	m_Acceleration = 0.4f;
	m_PullingToPoint = false;
	m_PullPoint = NiPoint3Constant::ZERO;
	m_HaltDistance = 0;
	m_TimeToTravel = 0;
	m_TimeTravelled = 0;
	m_CurrentSpeed = 0;
	m_MaxSpeed = 0;
	m_LockRotation = false;
	m_Path = nullptr;
	m_SourcePosition = m_Parent->GetPosition();
	m_Paused = false;
	m_SavedVelocity = NiPoint3Constant::ZERO;
	m_IsBounced = false;

	RegisterMsg(&MovementAIComponent::OnGetObjectReportInfo);
}

MovementAIComponent::~MovementAIComponent() {
	if (auto* const navMesh = GetCrowdNavMesh()) navMesh->RemoveAgent(m_CrowdAgent);
}

dNavMesh* MovementAIComponent::GetCrowdNavMesh() const {
	if (m_CrowdAgent < 0) return nullptr;
	auto* const navMesh = dpWorld::GetNavMesh();
	if (!navMesh || !navMesh->HasCrowd() || navMesh->GetCrowdId() != m_CrowdId) return nullptr;
	return navMesh;
}

void MovementAIComponent::DropCrowdAgent() {
	if (auto* const navMesh = GetCrowdNavMesh()) navMesh->RemoveAgent(m_CrowdAgent);
	m_CrowdAgent = -1;
	m_CrowdId = 0;
	if (!m_CrowdMoving) return;
	// Walks the rest alone
	m_CrowdMoving = false;
	SetDestination(m_CrowdTarget);
}

void MovementAIComponent::UpdateCrowdAgent(const float deltaTime) {
	auto* const navMesh = dpWorld::GetNavMesh();
	const bool hasCrowd = navMesh && navMesh->HasCrowd();
	// The agent's crowd is gone (another navmesh): it went with it
	if (m_CrowdAgent >= 0 && !GetCrowdNavMesh()) {
		m_CrowdAgent = -1;
		DropCrowdAgent();
	}
	if (!hasCrowd) return;

	// A smashed object is no obstacle; it gets an agent again once it is back
	const auto* const destroyable = m_Parent->GetComponent<DestroyableComponent>();
	if (destroyable && destroyable->GetIsDead()) {
		if (m_CrowdAgent >= 0) DropCrowdAgent();
		return;
	}

	const auto& position = m_Parent->GetPosition();
	if (m_CrowdAgent < 0) {
		if (m_CrowdRetryTimer > 0.0f) {
			m_CrowdRetryTimer -= deltaTime;
			return;
		}
		const auto [radius, height] = GetCrowdShape(m_Parent->GetLOT());
		dNavAgentParams params;
		params.radius = radius;
		params.height = height;
		params.maxSpeed = 0.0f;
		params.maxAcceleration = 0.0f;
		m_CrowdAgent = navMesh->AddAgent(position, params);
		if (m_CrowdAgent < 0) {
			m_CrowdRetryTimer = CROWD_RETRY_DELAY;
			return;
		}
		m_CrowdId = navMesh->GetCrowdId();
	}

	// Standing, or moved by something else than the crowd: the agent stays where the object is
	if (!m_CrowdMoving || m_Paused || IsKnockedBack() || m_PullingToPoint) {
		if (Distance2D(navMesh->GetAgentPosition(m_CrowdAgent), position) > CROWD_RESYNC_DISTANCE && !navMesh->TeleportAgent(m_CrowdAgent, position)) {
			// Off the navmesh: no agent until it is back on it
			DropCrowdAgent();
			m_CrowdRetryTimer = CROWD_RETRY_DELAY;
		}
	}
}

std::pair<float, float> MovementAIComponent::GetCrowdShape(const LOT lot) {
	const auto it = m_CrowdShapeCache.find(lot);
	if (it != m_CrowdShapeCache.end()) return it->second;

	auto* const componentRegistryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
	auto* const physicsComponentTable = CDClientManager::GetTable<CDPhysicsComponentTable>();
	auto componentID = componentRegistryTable->GetByIDAndType(lot, eReplicaComponentType::CONTROLLABLE_PHYSICS, -1);
	if (componentID == -1) componentID = componentRegistryTable->GetByIDAndType(lot, eReplicaComponentType::SIMPLE_PHYSICS, -1);
	const auto* const physicsComponent = componentID == -1 ? nullptr : physicsComponentTable->GetByID(componentID);

	std::pair<float, float> shape{ DEFAULT_CROWD_RADIUS, DEFAULT_CROWD_HEIGHT };
	if (physicsComponent && physicsComponent->playerRadius > 0.0f) shape.first = physicsComponent->playerRadius;
	if (physicsComponent && physicsComponent->playerHeight > 0.0f) shape.second = physicsComponent->playerHeight;
	m_CrowdShapeCache[lot] = shape;
	return shape;
}

// The level config: the attached path
// The MovementAIComponent row (an object made without one gets its info from the constructor)
void MovementAIComponent::LoadDataFromTemplate() {
	if (m_ComponentID <= 0) return;
	const auto componentID = m_ComponentID;
	const auto moveAIComp = CDClientManager::GetTable<CDMovementAIComponentTable>()->Query([componentID](const CDMovementAIComponent& entry) { return (entry.id == componentID); });
	if (moveAIComp.empty()) return;

	m_Info.movementType = moveAIComp[0].MovementType;
	m_Info.wanderRadius = moveAIComp[0].WanderRadius;
	m_Info.wanderSpeed = moveAIComp[0].WanderSpeed;
	m_Info.wanderChance = moveAIComp[0].WanderChance;
	m_Info.wanderDelayMin = moveAIComp[0].WanderDelayMin;
	m_Info.wanderDelayMax = moveAIComp[0].WanderDelayMax;
}

void MovementAIComponent::LoadConfigData() {
	// The level's wanderRadius over the row's, unless usewanderdb
	if (m_ComponentID > 0 && !m_Parent->GetVar<bool>(u"usewanderdb")) {
		const auto wanderOverride = m_Parent->GetVarAs<float>(u"wanderRadius");
		if (wanderOverride != 0.0f) m_Info.wanderRadius = wanderOverride;
	}

	//Try and fix the insane values:
	if (m_Info.wanderRadius > 5.0f) m_Info.wanderRadius *= 0.5f;
	if (m_Info.wanderRadius > 8.0f) m_Info.wanderRadius = 8.0f;
	if (m_Info.wanderSpeed > 0.5f) m_Info.wanderSpeed *= 0.5f;

	// A movement AI the object has only because it is scripted or has a path (id 0) follows only a movement path: a
	// moving platform's path belongs to its moving platform
	const auto pathName = m_Parent->GetVarAsString(u"attached_path");
	if (m_ComponentID == 0) {
		if (pathName.empty()) return;
		const auto* const path = Game::zoneManager->GetZone()->GetPath(pathName);
		if (!path || path->pathType != PathType::Movement) return;
	}
	// attached_path_start is the waypoint it walks to first (LWOMovementAIComponent::LoadConfigData)
	SetPath(pathName, m_Parent->GetVarAs<uint32_t>(u"attached_path_start"));
}

void MovementAIComponent::SetPath(const std::string pathName, const uint32_t startWaypoint) {
	const auto* const path = Game::zoneManager->GetZone()->GetPath(pathName);
	if (!pathName.empty()) LOG("WARNING: %s path %s", path ? "Found" : "Failed to find", pathName.c_str());
	SetPath(path, startWaypoint);
}

void MovementAIComponent::SetPath(const Path* const path, const uint32_t startWaypoint) {
	m_Path = path;
	if (!m_Path) return;
	SetMaxSpeed(1);
	SetCurrentSpeed(m_BaseSpeed);
	m_IsBounced = false;
	const auto& waypoints = m_Path->pathWaypoints;
	const uint32_t first = startWaypoint < waypoints.size() ? startWaypoint : 0;
	SetPath(std::vector<PathWaypoint>(waypoints.begin() + first, waypoints.end()));
	m_CurrentPathStart = first;
}

void MovementAIComponent::Pause() {
	if (m_Paused) return;
	m_Paused = true;
	// A stun doesn't stop a knockback mid air; the entity stays put once it lands
	if (IsKnockedBack()) {
		m_SavedVelocity = NiPoint3Constant::ZERO;
		return;
	}
	SetPosition(ApproximateLocation());
	m_SavedVelocity = GetVelocity();
	SetVelocity(NiPoint3Constant::ZERO);
	// The walk is held, not forgotten
	if (auto* const navMesh = GetCrowdNavMesh(); navMesh && m_CrowdMoving) {
		navMesh->StopAgent(m_CrowdAgent);
		m_CrowdSentPosition = m_Parent->GetPosition();
		m_CrowdSentVelocity = NiPoint3Constant::ZERO;
		m_CrowdTimeSinceSent = 0.0f;
	}
	Game::entityManager->SerializeEntity(m_Parent);
}

void MovementAIComponent::Resume() {
	if (!m_Paused) return;
	m_Paused = false;
	if (IsKnockedBack()) return;
	SetVelocity(m_SavedVelocity);
	// Turned to the walk it goes on with; one standing still (a guard after its spawn stun) keeps the way it faces.
	// Looking at the point it stands on gave a rotation about no axis (w 0.707, x y z 0), its placed turn lost.
	const auto position = m_Parent->GetPosition();
	if (!AtFinalWaypoint() && Distance2D(position, m_NextWaypoint) > 0.0f) SetRotation(QuatUtils::LookAt(position, m_NextWaypoint));
	if (auto* const navMesh = GetCrowdNavMesh(); navMesh && m_CrowdMoving) {
		if (m_CrowdFinalApproach) navMesh->SetAgentVelocity(m_CrowdAgent, m_CrowdApproachDirection * m_CrowdSpeed);
		else navMesh->SetAgentTarget(m_CrowdAgent, m_CrowdTarget);
		m_CrowdSentPosition = m_Parent->GetPosition();
		m_CrowdSentVelocity = m_SavedVelocity;
		m_CrowdTimeSinceSent = 0.0f;
	}
	m_SavedVelocity = NiPoint3Constant::ZERO;
	Game::entityManager->SerializeEntity(m_Parent);
}

void MovementAIComponent::Run(const float deltaTime) {
	UpdateCrowdAgent(deltaTime);

	if (IsKnockedBack()) {
		UpdateKnockback(deltaTime);
		return;
	}

	if (m_Paused) return;

	if (m_ActionsRunning) {
		if (m_BaseCombatAI && m_BaseCombatAI->GetState() != AiState::idle) {
			// A fight ends the wait
			m_ActionsRunning = false;
			m_WaypointPaused = false;
		} else {
			// The action delay counts down, then the actions after the one that paused run
			if (m_ActionDelay > 0.0f) m_ActionDelay -= deltaTime;
			if (m_ActionDelay <= 0.0f) RunWaypointActions();
		}
	}

	// Held at a waypoint with actions until ContinueWaypoints
	if (m_WaypointPaused) return;

	auto* const quickBuildComponent = m_Parent->GetComponent<QuickBuildComponent>();
	if (quickBuildComponent && quickBuildComponent->GetState() != eQuickBuildState::COMPLETED) return;

	if (m_PullingToPoint) {
		const auto source = GetCurrentWaypoint();

		const auto speed = deltaTime * 2.5f;

		NiPoint3 velocity = (m_PullPoint - source) * speed;

		SetPosition(source + velocity);

		if (Vector3::DistanceSquared(m_Parent->GetPosition(), m_PullPoint) < std::pow(2, 2)) {
			m_PullingToPoint = false;
		}

		return;
	}

	// A follow with a radius halts short of the target: it walks after it again once it is out of the radius, or the
	// follow ends there without keepFollowing
	if (m_FollowedTarget != LWOOBJID_EMPTY && m_FollowRadius > 0.0f && AtFinalWaypoint()) {
		if (m_KeepFollowing) ResumeFollow();
		else m_FollowedTarget = LWOOBJID_EMPTY;
	}

	// A script's GoTo is done once it stands; its FollowTarget once the follow has ended. Outside the tether the
	// arrival is not told.
	if (!m_ScriptMover.empty() && AtFinalWaypoint() && (m_ScriptMover == "GoTo" || m_FollowedTarget == LWOOBJID_EMPTY || !m_KeepFollowing) && IsWithinTether()) {
		EndScriptMover(true);
	}

	// Are we done?
	if (AtFinalWaypoint()) return;

	if (m_HaltDistance > 0) {
		// Prevent us from hugging the target
		if (Vector3::DistanceSquared(ApproximateLocation(), GetDestination()) < std::pow(m_HaltDistance, 2)) {
			Stop();
			return;
		}
	}

	// A pathing speed of 0 holds it where it is, and so does a max speed of 0 (a combat AI with pursuit speed 0, like
	// the Sentinel camp guards): it used to jump to the first point of the walk before standing still
	if (m_BaseSpeed <= 0.0f || m_MaxSpeed <= 0.0f) return;

	if (m_CrowdMoving) {
		const bool arrived = StepCrowdMove(deltaTime);
		const auto position = m_Parent->GetPosition();
		// As below: an idle patrol carries its home along
		const bool idleNotResetting = m_Path && m_BaseCombatAI && m_BaseCombatAI->GetState() == AiState::idle && !m_BaseCombatAI->GetOutOfCombat() && !m_BaseCombatAI->GetIsTethering();
		if (idleNotResetting) m_BaseCombatAI->SetStartingPosition(position);
		if (!arrived) return;

		// At the end of the walk, as at the last corner below
		m_SourcePosition = position;
		m_TimeToTravel = 0.0f;
		m_TimeTravelled = 0.0f;
		m_PathIndex = static_cast<uint32_t>(m_InterpolatedWaypoints.size());
		if (!m_BaseCombatAI || idleNotResetting) {
			const auto waypointNum = m_IsBounced ? m_CurrentPath.size() : m_CurrentPathStart + m_CurrentPathWaypointCount - m_CurrentPath.size() - 1;
			ArriveAtWaypoint(waypointNum);
		} else {
			Stop();
		}
		// Nothing walks it on: its agent stands
		if (!m_CrowdMoving) StopCrowdMove();
		Game::entityManager->SerializeEntity(m_Parent);
		return;
	}

	m_TimeTravelled += deltaTime;

	const auto approxPos = ApproximateLocation();
	SetPosition(approxPos);
	// Set the AIs new home based on where our current waypoint is IF wehave a path, we're idle, not out of combat (grace period if you left the radius),
	// and we're not tethering to home, that way we can return to this
	// when resuming the pathing after losing aggro while moving the aggro hitbox with us
	const bool idleNotResetting = m_Path && m_BaseCombatAI && m_BaseCombatAI->GetState() == AiState::idle && !m_BaseCombatAI->GetOutOfCombat() && !m_BaseCombatAI->GetIsTethering();
	if (idleNotResetting) {
		m_BaseCombatAI->SetStartingPosition(approxPos);
	}

	if (m_TimeTravelled < m_TimeToTravel) return;
	m_TimeTravelled = 0.0f;

	const auto source = GetCurrentWaypoint();

	SetPosition(source);
	m_SourcePosition = source;

	if (m_Acceleration > 0 && m_BaseSpeed > 0 && AdvanceWaypointIndex()) // Do we have another waypoint to seek?
	{
		m_NextWaypoint = GetCurrentWaypoint();
		if (m_NextWaypoint == source) {
			m_TimeToTravel = 0.0f;
		} else {
			m_CurrentSpeed = std::min(m_CurrentSpeed + m_Acceleration, m_MaxSpeed);

			// scale speed based on base speed, and by any speed buffs or slows on this entity
			auto speed = m_CurrentSpeed * m_BaseSpeed;
			const auto* const controllablePhysics = m_Parent->GetComponent<ControllablePhysicsComponent>();
			if (controllablePhysics && controllablePhysics->GetSpeedMultiplier() > 0.0f) speed *= controllablePhysics->GetSpeedMultiplier();

			const auto delta = m_NextWaypoint - source;

			// Normalize the vector
			const auto length = delta.Length();
			if (length > 0.0f) {
				SetVelocity((delta / length) * speed);
			}

			// Calclute the time it will take to reach the next waypoint with the current speed
			m_TimeTravelled = 0.0f;
			m_TimeToTravel = length / speed;

			SetRotation(QuatUtils::LookAt(source, m_NextWaypoint));
		}
	} else {
		// Only try to renew or continue the path if we're in the idle or spawn state and we actually have a combatAI component
		if (!m_BaseCombatAI || (idleNotResetting)) {
			// Check if there are more waypoints in the queue, if so set our next destination to the next waypoint
			const auto waypointNum = m_IsBounced ? m_CurrentPath.size() : m_CurrentPathStart + m_CurrentPathWaypointCount - m_CurrentPath.size() - 1;
			ArriveAtWaypoint(waypointNum);
		} else {
			Stop();
		}
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

bool MovementAIComponent::ContinuePath() {
	if (m_CurrentPath.empty()) {
		if (m_Path) {
			if (m_Path->pathBehavior == PathBehavior::Loop) {
				SetPath(m_Path->pathWaypoints);
			} else if (m_Path->pathBehavior == PathBehavior::Bounce) {
				m_IsBounced = !m_IsBounced;
				std::vector<PathWaypoint> waypoints = m_Path->pathWaypoints;
				if (m_IsBounced) std::ranges::reverse(waypoints);
				// It turns round at the end: on to the waypoint before it, not to the end again
				// (PathFollowWaypointsHelper: waypoint 1, or count - 2)
				const bool turns = waypoints.size() > 1;
				if (turns) waypoints.erase(waypoints.begin());
				SetPath(waypoints);
				if (turns && !m_IsBounced) m_CurrentPathStart = 1;
			} else if (m_Path->pathBehavior == PathBehavior::Once) {
				// In this case we intended to follow a path and once we've followed it we camp there, otherwise we'd just wander home again.
				Stop();
				return false;
			}
		} else {
			Stop();
			if (m_FollowedTarget != LWOOBJID_EMPTY && !m_KeepFollowing) {
				// It arrived: a follow that does not keep following ends here
				m_FollowedTarget = LWOOBJID_EMPTY;
			} else if (m_FollowedTarget != LWOOBJID_EMPTY && m_FollowRadius <= 0.0f) {
				GameMessages::GetPosition getPos;
				if (!getPos.Send(m_FollowedTarget)) {
					LOG("Target %llu does not exist anymore to follow", m_FollowedTarget);
					m_FollowedTarget = LWOOBJID_EMPTY;
				} else if (!LeftTether()) {
					SetDestination(getPos.pos);
				}
			}
			return false;
		}
	} else {
		SetDestination(m_CurrentPath.top().position);

		m_CurrentPath.pop();
	}
	return true;
}

const MovementAIInfo& MovementAIComponent::GetInfo() const {
	return m_Info;
}

bool MovementAIComponent::AdvanceWaypointIndex() {
	if (m_PathIndex >= m_InterpolatedWaypoints.size()) {
		return false;
	}

	m_PathIndex++;

	return true;
}

NiPoint3 MovementAIComponent::GetCurrentWaypoint() const {
	return m_PathIndex >= m_InterpolatedWaypoints.size() ? m_Parent->GetPosition() : m_InterpolatedWaypoints[m_PathIndex];
}

NiPoint3 MovementAIComponent::ApproximateLocation() const {
	auto source = m_SourcePosition;
	if (AtFinalWaypoint()) return m_Parent->GetPosition();
	// The crowd puts it where it is every frame
	if (m_CrowdMoving) return m_Parent->GetPosition();

	auto destination = m_NextWaypoint;

	auto percentageToWaypoint = m_TimeToTravel > 0 ? m_TimeTravelled / m_TimeToTravel : 0;

	auto approximation = source + ((destination - source) * percentageToWaypoint);

	if (dpWorld::IsLoaded()) {
		approximation.y = dpWorld::GetNavMesh()->GetHeightAtPoint(approximation);
	}

	return approximation;
}

bool MovementAIComponent::Warp(const NiPoint3& point) {
	m_Knockback.Cancel();
	m_DestinationAfterKnockback.reset();
	Stop();

	NiPoint3 destination = point;

	if (dpWorld::IsLoaded()) {
		destination.y = dpWorld::GetNavMesh()->GetHeightAtPoint(point);

		if (std::abs(destination.y - point.y) > 3) {
			return false;
		}
	}

	SetPosition(destination);

	Game::entityManager->SerializeEntity(m_Parent);

	return true;
}

void MovementAIComponent::Stop() {
	m_DestinationAfterKnockback.reset();
	// StopPathing ends the path following, and any wait at a waypoint with it
	m_WaypointPaused = false;
	m_MoveOrders++;
	if (AtFinalWaypoint()) return;

	SetPosition(ApproximateLocation());
	StopCrowdMove();

	SetVelocity(NiPoint3Constant::ZERO);

	m_TimeToTravel = 0;
	m_TimeTravelled = 0;

	m_AtFinalWaypoint = true;

	m_InterpolatedWaypoints.clear();
	while (!m_CurrentPath.empty()) m_CurrentPath.pop();
	m_CurrentPathWaypointCount = 0;

	m_PathIndex = 0;

	m_CurrentSpeed = 0;

	Game::entityManager->SerializeEntity(m_Parent);
}

void MovementAIComponent::PullToPoint(const NiPoint3& point) {
	m_Knockback.Cancel();
	Stop();

	m_PullingToPoint = true;
	m_PullPoint = point;
}

void MovementAIComponent::SetPath(std::vector<PathWaypoint> path) {
	if (path.empty()) return;
	m_CurrentPathStart = 0;
	while (!m_CurrentPath.empty()) m_CurrentPath.pop();
	std::for_each(path.rbegin(), path.rend() - 1, [this](const PathWaypoint& point) {
		this->m_CurrentPath.push(point);
		});

	m_CurrentPathWaypointCount = path.size();
	SetDestination(path.front().position);
}

float MovementAIComponent::GetBaseSpeed(LOT lot) {
	// Check if the lot is in the cache
	const auto& it = m_PhysicsSpeedCache.find(lot);

	if (it != m_PhysicsSpeedCache.end()) {
		return it->second;
	}

	CDComponentsRegistryTable* componentRegistryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
	CDPhysicsComponentTable* physicsComponentTable = CDClientManager::GetTable<CDPhysicsComponentTable>();

	int32_t componentID;
	CDPhysicsComponent* physicsComponent = nullptr;

	componentID = componentRegistryTable->GetByIDAndType(lot, eReplicaComponentType::CONTROLLABLE_PHYSICS, -1);

	if (componentID == -1) {
		componentID = componentRegistryTable->GetByIDAndType(lot, eReplicaComponentType::SIMPLE_PHYSICS, -1);
	}

	physicsComponent = physicsComponentTable->GetByID(componentID);

	// Client defaults speed to 10 and if the speed is also null in the table, it defaults to 10.
	float speed = physicsComponent != nullptr ? physicsComponent->speed : 10.0f;

	float delta = fabs(speed) - 1.0f;

	if (delta <= std::numeric_limits<float>::epsilon()) speed = 10.0f;

	m_PhysicsSpeedCache[lot] = speed;

	return speed;
}

float MovementAIComponent::GetRemainingPathDistance() const {
	if (m_InterpolatedWaypoints.empty() || m_PathIndex >= m_InterpolatedWaypoints.size()) {
		return 0.0f;
	}

	float total = NiPoint3::Distance(m_Parent->GetPosition(), m_InterpolatedWaypoints[m_PathIndex]);
	for (size_t i = m_PathIndex; i + 1 < m_InterpolatedWaypoints.size(); ++i) {
		total += NiPoint3::Distance(m_InterpolatedWaypoints[i], m_InterpolatedWaypoints[i + 1]);
	}
	return total;
}

void MovementAIComponent::SetPosition(const NiPoint3& value) {
	m_Parent->SetPosition(value);
}

void MovementAIComponent::SetRotation(const NiQuaternion& value) {
	if (!m_LockRotation) m_Parent->SetRotation(value);
}

NiPoint3 MovementAIComponent::GetVelocity() const {
	auto* controllablePhysicsComponent = m_Parent->GetComponent<ControllablePhysicsComponent>();

	if (controllablePhysicsComponent != nullptr) {
		return controllablePhysicsComponent->GetVelocity();
	}

	auto* simplePhysicsComponent = m_Parent->GetComponent<SimplePhysicsComponent>();

	if (simplePhysicsComponent != nullptr) {
		return simplePhysicsComponent->GetVelocity();
	}

	return NiPoint3Constant::ZERO;

}

void MovementAIComponent::SetVelocity(const NiPoint3& value) {
	auto* controllablePhysicsComponent = m_Parent->GetComponent<ControllablePhysicsComponent>();

	if (controllablePhysicsComponent != nullptr) {
		controllablePhysicsComponent->SetVelocity(value);

		return;
	}

	auto* simplePhysicsComponent = m_Parent->GetComponent<SimplePhysicsComponent>();

	if (simplePhysicsComponent != nullptr) {
		simplePhysicsComponent->SetVelocity(value);
	}
}

void MovementAIComponent::SetDestination(const NiPoint3 destination) {
	if (m_PullingToPoint) return;
	// A new GoTo (or the next waypoint, or another path) replaces the wait at a waypoint
	m_WaypointPaused = false;
	m_MoveOrders++;
	if (IsKnockedBack()) {
		m_DestinationAfterKnockback = destination;
		return;
	}

	const auto location = ApproximateLocation();

	if (!AtFinalWaypoint()) {
		SetPosition(location);
	}

	m_SourcePosition = location;

	std::vector<NiPoint3> computedPath;
	if (dpWorld::IsLoaded()) {
		computedPath = dpWorld::GetNavMesh()->GetPath(m_Parent->GetPosition(), destination, m_Info.wanderSpeed);
	}

	// Somehow failed
	if (computedPath.empty()) {
		// Than take 10 points between the current position and the destination and make that the path

		auto start = location;

		auto delta = destination - start;

		auto step = delta / 10.0f;

		for (int i = 0; i < 10; i++) {
			start += step;

			computedPath.push_back(start);
		}
	}

	// The path is walked without collision, so an enemy's stops at walls it can't cross (navmesh carvers, enemy only
	// blockers); with nothing left to walk it stays where it is. A patrol along its level path is left as designed.
	// Pets are walked here too, and their group (3) is the one the pet ranch's "PR - Pet Blocker" (group 18) touches:
	// the client's filter lets pets collide with it and players through.
	const bool patrolling = m_Path && m_BaseCombatAI && m_BaseCombatAI->GetState() == AiState::idle;
	const bool isPet = m_Parent->HasComponent(eReplicaComponentType::PET);
	if ((m_BaseCombatAI && !patrolling) || isPet) {
		computedPath = dpWorld::ClampPath(m_Parent->GetPosition(), std::move(computedPath), static_cast<uint32_t>(m_Parent->GetCollisionGroup()));
		if (computedPath.empty()) computedPath.push_back(m_Parent->GetPosition());
	}

	m_InterpolatedWaypoints.clear();

	// Simply path
	for (auto& point : computedPath) {
		if (dpWorld::IsLoaded()) {
			point.y = dpWorld::GetNavMesh()->GetHeightAtPoint(point);
		}

		m_InterpolatedWaypoints.push_back(point);
	}

	m_PathIndex = 0;

	m_TimeTravelled = 0;
	m_TimeToTravel = 0;

	m_AtFinalWaypoint = false;

	// On a navmesh with a crowd the crowd walks it there, round the others
	StartCrowdMove();
}

float MovementAIComponent::GetWalkSpeed(const float currentSpeed) const {
	auto speed = currentSpeed * m_BaseSpeed;
	const auto* const controllablePhysics = m_Parent->GetComponent<ControllablePhysicsComponent>();
	if (controllablePhysics && controllablePhysics->GetSpeedMultiplier() > 0.0f) speed *= controllablePhysics->GetSpeedMultiplier();
	return speed;
}

bool MovementAIComponent::StartCrowdMove() {
	const bool wasMoving = m_CrowdMoving;
	m_CrowdMoving = false;
	m_CrowdFinalApproach = false;
	if (m_InterpolatedWaypoints.empty() || m_Acceleration <= 0.0f || m_BaseSpeed <= 0.0f) return false;
	// The agent, where the object stands
	UpdateCrowdAgent(0.0f);
	auto* const navMesh = GetCrowdNavMesh();
	if (!navMesh) return false;

	// The speed ramp, as each stretch of the walk alone steps it
	const float currentSpeed = std::min(m_CurrentSpeed + m_Acceleration, m_MaxSpeed);
	const float speed = GetWalkSpeed(currentSpeed);
	if (speed <= 0.0f) return false;

	const auto [radius, height] = GetCrowdShape(m_Parent->GetLOT());
	dNavAgentParams params;
	params.radius = radius;
	params.height = height;
	params.maxSpeed = speed;
	params.maxAcceleration = speed * CROWD_ACCELERATION_FACTOR;
	navMesh->SetAgentParams(m_CrowdAgent, params);
	const auto target = m_InterpolatedWaypoints.back();
	if (!navMesh->SetAgentTarget(m_CrowdAgent, target)) return false;

	m_CurrentSpeed = currentSpeed;
	m_CrowdSpeed = speed;
	m_CrowdMoving = true;
	m_CrowdTarget = target;
	m_CrowdProgressPosition = m_Parent->GetPosition();
	m_CrowdNoProgressTime = 0.0f;
	m_NextWaypoint = m_InterpolatedWaypoints[std::min<size_t>(1, m_InterpolatedWaypoints.size() - 1)];
	if (!wasMoving) {
		m_CrowdSendStart = true;
		m_CrowdTimeSinceSent = 0.0f;
	}
	// A held walk goes on with Resume
	if (m_Paused) navMesh->StopAgent(m_CrowdAgent);
	return true;
}

void MovementAIComponent::StopCrowdMove() {
	m_CrowdMoving = false;
	m_CrowdFinalApproach = false;
	m_CrowdSendStart = false;
	if (auto* const navMesh = GetCrowdNavMesh()) navMesh->StopAgent(m_CrowdAgent);
}

bool MovementAIComponent::StepCrowdMove(const float deltaTime) {
	auto* const navMesh = GetCrowdNavMesh();
	if (!navMesh) {
		DropCrowdAgent();
		return false;
	}

	const auto position = navMesh->GetAgentPosition(m_CrowdAgent);
	const auto velocity = navMesh->GetAgentVelocity(m_CrowdAgent);
	SetPosition(position);
	SetVelocity(velocity);
	if (Length2D(velocity) > 0.1f) SetRotation(QuatUtils::LookAt(position, position + velocity));

	const auto [radius, height] = GetCrowdShape(m_Parent->GetLOT());
	// Slowed or sped up on the way
	const float speed = GetWalkSpeed(m_CurrentSpeed);
	if (speed > 0.0f && std::abs(speed - m_CrowdSpeed) > 0.01f) {
		dNavAgentParams params;
		params.radius = radius;
		params.height = height;
		params.maxSpeed = speed;
		params.maxAcceleration = speed * CROWD_ACCELERATION_FACTOR;
		navMesh->SetAgentParams(m_CrowdAgent, params);
		m_CrowdSpeed = speed;
	}

	// The corners it passed
	const float reach = std::max(radius, 1.0f);
	while (m_PathIndex + 1 < m_InterpolatedWaypoints.size() && Distance2D(position, m_InterpolatedWaypoints[m_PathIndex]) < reach) m_PathIndex++;
	if (m_PathIndex < m_InterpolatedWaypoints.size()) m_NextWaypoint = m_InterpolatedWaypoints[m_PathIndex];

	const float distance = Distance2D(position, m_CrowdTarget);
	bool arrived = distance <= CROWD_ARRIVE_DISTANCE;
	if (!arrived && m_CrowdFinalApproach) {
		// Past it counts as there
		const auto toTarget = m_CrowdTarget - position;
		if (toTarget.x * m_CrowdApproachDirection.x + toTarget.z * m_CrowdApproachDirection.z <= 0.0f) arrived = true;
		else navMesh->SetAgentVelocity(m_CrowdAgent, Direction2D(position, m_CrowdTarget) * m_CrowdSpeed);
	} else if (!arrived && distance <= std::max(radius * CROWD_FINAL_APPROACH_RADII, 1.0f)) {
		m_CrowdFinalApproach = true;
		m_CrowdApproachDirection = Direction2D(position, m_CrowdTarget);
		navMesh->SetAgentVelocity(m_CrowdAgent, m_CrowdApproachDirection * m_CrowdSpeed);
	}

	if (!arrived) {
		if (Distance2D(position, m_CrowdProgressPosition) >= CROWD_STUCK_DISTANCE) {
			m_CrowdProgressPosition = position;
			m_CrowdNoProgressTime = 0.0f;
		} else {
			m_CrowdNoProgressTime += deltaTime;
			if (m_CrowdNoProgressTime >= CROWD_STUCK_TIME) arrived = true;
		}
	}

	if (arrived) {
		m_CrowdMoving = false;
		m_CrowdFinalApproach = false;
		m_CrowdSendStart = false;
		return true;
	}

	// The clients carry it along the last velocity they got: tell them again when that is off
	m_CrowdTimeSinceSent += deltaTime;
	const float speedNow = Length2D(velocity);
	bool send = false;
	if (m_CrowdSendStart) {
		send = speedNow >= m_CrowdSpeed * CROWD_START_SEND_SPEED || m_CrowdTimeSinceSent >= CROWD_START_SEND_WAIT;
	} else if (m_CrowdTimeSinceSent >= CROWD_SEND_INTERVAL) {
		const auto guess = m_CrowdSentPosition + m_CrowdSentVelocity * m_CrowdTimeSinceSent;
		const float sentSpeed = Length2D(m_CrowdSentVelocity);
		const float turn = speedNow > 0.1f && sentSpeed > 0.1f ? (velocity.x * m_CrowdSentVelocity.x + velocity.z * m_CrowdSentVelocity.z) / (speedNow * sentSpeed) : 1.0f;
		send = Distance2D(guess, position) > CROWD_SEND_ERROR
			|| std::abs(speedNow - sentSpeed) > CROWD_SEND_SPEED_CHANGE * std::max(sentSpeed, 1.0f)
			|| turn < CROWD_SEND_TURN_COS;
	}
	if (send) {
		Game::entityManager->SerializeEntity(m_Parent);
		m_CrowdSentPosition = position;
		m_CrowdSentVelocity = velocity;
		m_CrowdTimeSinceSent = 0.0f;
		m_CrowdSendStart = false;
	}
	return false;
}

NiPoint3 MovementAIComponent::GetDestination() const {
	return m_InterpolatedWaypoints.empty() ? m_Parent->GetPosition() : m_InterpolatedWaypoints.back();
}

void MovementAIComponent::SetMaxSpeed(const float value) {
	if (value == m_MaxSpeed) return;
	m_MaxSpeed = value;
	m_Acceleration = value / 5.0f;
}

void MovementAIComponent::ArriveAtWaypoint(const uint32_t waypointNum) {
	const auto* const path = m_Path;
	const bool hasActions = path && waypointNum < path->pathWaypoints.size() && !path->pathWaypoints[waypointNum].actions.empty();
	m_ActionsRunning = false;
	m_ActionPath = path;
	m_ActionWaypoint = waypointNum;
	m_Arriving = true;
	// It holds here until ContinueWaypoints; a waypoint without actions never holds it
	if (hasActions) SetVelocity(NiPoint3Constant::ZERO);
	const auto orders = m_MoveOrders;
	m_WaypointPaused = hasActions;

	// Arrived
	m_Parent->GetScript()->OnWaypointReached(m_Parent, waypointNum);
	if (path && waypointNum < path->pathWaypoints.size()) {
		GameMessages::Arrived arrived;
		arrived.target = m_Parent->GetObjectID();
		arrived.pathType = "Waypoint";
		arrived.hasPath = true;
		arrived.pathName = path->pathName;
		arrived.wayPoint = static_cast<int32_t>(waypointNum);
		arrived.isLastPoint = waypointNum + 1 == path->pathWaypoints.size();
		arrived.actions = path->pathWaypoints[waypointNum].actions;
		m_Parent->HandleMsg(arrived);
	}
	// A callback may add another
	const auto callbacks = m_WaypointReachedCallbacks;
	for (const auto& callback : callbacks) callback(waypointNum);

	// The movement AI runs them unless the object's Lua AI does
	if (hasActions && !m_ScriptRunsWaypointActions && m_WaypointPaused && orders == m_MoveOrders) {
		m_NextAction = 0;
		m_ActionDelay = 0.0f;
		m_ActionsEndPath = path->pathBehavior == PathBehavior::Once && waypointNum + 1 == path->pathWaypoints.size();
		m_ActionsRunning = true;
		RunWaypointActions();
	}
	m_Arriving = false;

	// Nothing held it here and nothing gave it somewhere else to go: on to the next waypoint
	if (!m_WaypointPaused && orders == m_MoveOrders) ContinuePath();
}

void MovementAIComponent::RunWaypointActions() {
	if (!m_ActionsRunning || !m_ActionPath || m_ActionWaypoint >= m_ActionPath->pathWaypoints.size()) {
		m_ActionsRunning = false;
		return;
	}
	const auto& actions = m_ActionPath->pathWaypoints[m_ActionWaypoint].actions;
	while (m_ActionsRunning && m_NextAction < actions.size()) {
		const auto [name, value] = actions[m_NextAction++];
		if (!RunWaypointAction(name, value)) return;
	}
	if (!m_ActionsRunning) return;
	m_ActionsRunning = false;
	// The end of a once path has nowhere to go on to: no ContinueWaypoints, and unless an action sent it elsewhere it
	// stops there
	if (!m_ActionsEndPath) ContinueWaypoints();
	else if (m_WaypointPaused) Stop();
}

void MovementAIComponent::ContinueWaypoints() {
	if (!m_WaypointPaused) return;
	m_WaypointPaused = false;
	// Sent while it arrives: it goes on once the arrival is done
	if (m_Arriving) return;
	if (ContinuePath()) Game::entityManager->SerializeEntity(m_Parent);
}

namespace {
	// The client's lists split at any of ",;:"
	std::vector<std::string> SplitActionValue(const std::string& value) {
		std::vector<std::string> parts;
		size_t start = 0;
		while (true) {
			const auto end = value.find_first_of(",;:", start);
			parts.push_back(value.substr(start, end == std::string::npos ? std::string::npos : end - start));
			if (end == std::string::npos) break;
			start = end + 1;
		}
		return parts;
	}

	// _wtoi and _wtof: the number at the start of the text, 0 without one
	int32_t ToInt(const std::string& value) { return std::atoi(value.c_str()); }
	float ToFloat(const std::string& value) { return static_cast<float>(std::atof(value.c_str())); }
}

bool MovementAIComponent::RunWaypointAction(const std::string& name, const std::string& value) {
	LOG_DEBUG("Waypoint action %s=%s on %llu", name.c_str(), value.c_str(), m_Parent->GetObjectID());
	const auto* const path = m_ActionPath;
	const auto selfID = m_Parent->GetObjectID();

	if (name == "bounce") {
		if (path) {
			const auto count = static_cast<uint32_t>(path->pathWaypoints.size());
			// A path of one waypoint has nowhere to bounce to
			if (count == 1) return false;
			if (count > 1) {
				// Two waypoints on: a loop path wraps round, a once path stops at its end; next to an end it is the
				// waypoint on the other side
				const auto current = m_ActionWaypoint;
				auto target = current + 2;
				if (path->pathBehavior == PathBehavior::Once) while (target >= count) target--;
				if (path->pathBehavior != PathBehavior::Bounce && target >= count) target -= count;
				if (current == count - 2) target = count - 1;
				else if (current == count - 1) target = count - 2;
				if (target < count) BounceTo(path->pathWaypoints[target].position, ToFloat(value));
			}
		}
		m_ActionDelay = BOUNCE_ACTION_DELAY;
		return false;
	}
	if (name == "stop") {
		// StopMoving
		Stop();
		return false;
	}
	if (name == "groupemote") {
		// "group,emoteID,LOT,LOT...": the group's objects (itself too) of one of the LOTs play the emote
		const auto parts = SplitActionValue(value);
		const auto emoteID = parts.size() > 1 ? ToInt(parts[1]) : 0;
		for (auto* const member : Game::entityManager->GetEntitiesInGroup(parts[0])) {
			for (size_t i = 2; i < parts.size(); i++) {
				if (member->GetLOT() != ToInt(parts[i])) continue;
				GameMessages::PlayEmote emote;
				emote.target = member->GetObjectID();
				emote.emoteID = emoteID;
				emote.Send(UNASSIGNED_SYSTEM_ADDRESS);
			}
		}
		return true;
	}
	if (name == "setvar") return true; // Empty in the client
	if (name == "castskill") {
		if (!value.empty()) {
			auto* const skillComponent = m_Parent->GetComponent<SkillComponent>();
			if (skillComponent) skillComponent->CastSkill(ToInt(value));
		}
		return true;
	}
	if (name == "eqInvent" || name == "unInvent") {
		auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
		if (inventoryComponent) {
			// GetInventoryItemInSlot: the value is not read
			auto* const item = inventoryComponent->GetInventory(eInventoryType::ITEMS)->FindItemBySlot(0);
			if (item && name == "eqInvent") inventoryComponent->EquipItem(item);
			else if (item) inventoryComponent->UnEquipItem(item);
		}
		return true;
	}
	if (name == "delay") {
		m_ActionDelay = ToFloat(value);
		return false;
	}
	if (name == "emote" || name == "femote") {
		// It waits for the animation of that name, and plays the emote of that number
		m_ActionDelay = RenderComponent::GetAnimationTime(m_Parent, GeneralUtils::ASCIIToUTF16(value));
		GameMessages::PlayEmote emote;
		emote.target = selfID;
		emote.emoteID = ToInt(value);
		emote.Send(UNASSIGNED_SYSTEM_ADDRESS);
		return false;
	}
	if (name == "teleport") {
		const auto parts = SplitActionValue(value);
		if (parts.size() >= 3) {
			SetPosition({ ToFloat(parts[0]), ToFloat(parts[1]), ToFloat(parts[2]) });
			m_SourcePosition = m_Parent->GetPosition();
			Game::entityManager->SerializeEntity(m_Parent);
		}
		return true;
	}
	if (name == "pathspeed") {
		// SetPathingSpeed: below 0 is 0
		m_BaseSpeed = GetBaseSpeed(m_Parent->GetLOT()) * std::max(ToFloat(value), 0.0f);
		return true;
	}
	if (name == "removeNPC") {
		// The objects of the faction in its KillOBJS proximity go a second later
		const auto* const proximity = m_Parent->GetComponent<ProximityMonitorComponent>();
		if (!proximity) return true;
		const auto faction = ToInt(value);
		for (const auto objectID : proximity->GetProximityObjects(KILL_OBJECTS_PROXIMITY)) {
			const auto* const other = Game::entityManager->GetEntity(objectID);
			const auto* const destroyable = other ? other->GetComponent<DestroyableComponent>() : nullptr;
			if (!destroyable || !destroyable->HasFaction(faction)) continue;
			m_Parent->AddCallbackTimer(DELETE_ACTION_DELAY, [objectID]() {
				auto* const target = Game::entityManager->GetEntity(objectID);
				if (target) Game::entityManager->DestroyEntity(target);
				});
		}
		return true;
	}
	if (name == "changeWP") {
		// "path" or "path,waypoint" (LWOMovementAIComponent::ProgessChangeWPAciton)
		const auto parts = SplitActionValue(value);
		SetPath(parts[0], parts.size() > 1 ? static_cast<uint32_t>(std::max(ToInt(parts[1]), 0)) : 0);
		return true;
	}
	if (name == "DeleteSelf" || name == "removeself") {
		m_Parent->AddCallbackTimer(DELETE_ACTION_DELAY, [selfID]() {
			auto* const self = Game::entityManager->GetEntity(selfID);
			if (self) Game::entityManager->DestroyEntity(self);
			});
		return true;
	}
	if (name == "killself") {
		m_Parent->Smash(selfID, eKillType::SILENT);
		return true;
	}
	if (name == "spawnOBJ") {
		// The LOT where it stands, owned by it, with its pathset and SpawnedVar; then it dies
		EntityInfo info{};
		info.lot = ToInt(value);
		info.pos = m_Parent->GetPosition();
		info.rot = m_Parent->GetRotation();
		info.spawnerID = selfID;
		const auto pathset = m_Parent->GetVar<std::u16string>(u"pathset");
		if (!pathset.empty()) {
			info.settings.Insert<std::u16string>(u"pathset", pathset);
			info.settings.Insert<std::u16string>(u"SpawnedVar", m_Parent->GetVar<std::u16string>(u"SpawnedVar"));
		}
		auto* const spawned = Game::entityManager->CreateEntity(info, nullptr, m_Parent);
		if (spawned) Game::entityManager->ConstructEntity(spawned);
		m_Parent->Smash(selfID, eKillType::SILENT);
		return true;
	}
	if (name == "playSound") {
		GameMessages::PlayNDAudioEmitter(selfID, value).Send(UNASSIGNED_SYSTEM_ADDRESS);
		return true;
	}
	// Any other name holds it until the next frame
	return false;
}

void MovementAIComponent::BounceTo(const NiPoint3& destination, const float speed) {
	auto gravity = Game::zoneManager ? Game::zoneManager->GetWorldConfig().peGravityValue : 0.0f;
	if (gravity <= 0.0f) gravity = DEFAULT_GRAVITY;
	const auto start = m_Parent->GetPosition();
	// Up at the bounce speed, falling onto the point
	const float up = std::max(speed, 0.0f);
	const float drop = start.y - destination.y;
	const float root = up * up + 2.0f * gravity * drop;
	if (root < 0.0f || up + std::sqrt(root) <= 0.0f) {
		SetPosition(destination);
		return;
	}
	const float time = (up + std::sqrt(root)) / gravity;
	const NiPoint3 vector{ (destination.x - start.x) / time, up, (destination.z - start.z) / time };

	// The path is still followed after the landing
	auto path = m_CurrentPath;
	const auto count = m_CurrentPathWaypointCount;
	const auto pathStart = m_CurrentPathStart;
	const auto paused = m_WaypointPaused;
	Knockback(vector);
	m_CurrentPath = std::move(path);
	m_CurrentPathWaypointCount = count;
	m_CurrentPathStart = pathStart;
	m_WaypointPaused = paused;
}

bool MovementAIComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {

	auto& movementInfo = reportInfo.info->PushDebug("MovementAI");
	if (m_Path) {
		movementInfo.PushDebug<AMFStringValue>("Path") = m_Path->pathName;
	}

	auto& movementAiInfo = movementInfo.PushDebug("Movement AI Info");
	movementAiInfo.PushDebug<AMFStringValue>("Movement Type") = m_Info.movementType;
	movementAiInfo.PushDebug<AMFDoubleValue>("Wander Radius") = m_Info.wanderRadius;
	movementAiInfo.PushDebug<AMFDoubleValue>("Wander Speed") = m_Info.wanderSpeed;
	movementAiInfo.PushDebug<AMFDoubleValue>("Wander Chance") = m_Info.wanderChance;
	movementAiInfo.PushDebug<AMFDoubleValue>("Wander Delay Min") = m_Info.wanderDelayMin;
	movementAiInfo.PushDebug<AMFDoubleValue>("Wander Delay Max") = m_Info.wanderDelayMax;

	auto& speedInfo = movementInfo.PushDebug("Speed Info");
	speedInfo.PushDebug<AMFDoubleValue>("Base Speed") = m_BaseSpeed;
	speedInfo.PushDebug<AMFDoubleValue>("Max Speed") = m_MaxSpeed;
	speedInfo.PushDebug<AMFDoubleValue>("Current Speed") = m_CurrentSpeed;
	speedInfo.PushDebug<AMFDoubleValue>("Acceleration") = m_Acceleration;

	movementInfo.PushDebug<AMFDoubleValue>("Halt Distance") = m_HaltDistance;
	movementInfo.PushDebug<AMFDoubleValue>("Time To Travel") = m_TimeToTravel;
	movementInfo.PushDebug<AMFDoubleValue>("Time Travelled") = m_TimeTravelled;
	movementInfo.PushDebug<AMFBoolValue>("Lock Rotation") = m_LockRotation;
	movementInfo.PushDebug<AMFBoolValue>("Paused") = m_Paused;
	movementInfo.PushDebug<AMFDoubleValue>("Pulling To Point") = m_PullingToPoint;
	movementInfo.PushDebug<AMFBoolValue>("At Final Waypoint") = m_AtFinalWaypoint;

	auto& pullPointInfo = movementInfo.PushDebug("Pull Point").PushDebug(m_PullPoint);

	auto& crowdInfo = movementInfo.PushDebug("Crowd");
	crowdInfo.PushDebug<AMFIntValue>("Agent") = GetCrowdNavMesh() ? m_CrowdAgent : -1;
	crowdInfo.PushDebug<AMFBoolValue>("Walking") = m_CrowdMoving;
	crowdInfo.PushDebug<AMFBoolValue>("Final Approach") = m_CrowdFinalApproach;
	crowdInfo.PushDebug<AMFDoubleValue>("Speed") = m_CrowdSpeed;
	crowdInfo.PushDebug("Target").PushDebug(m_CrowdTarget);
	if (auto* const navMesh = dpWorld::GetNavMesh(); navMesh && navMesh->HasCrowd()) {
		crowdInfo.PushDebug<AMFIntValue>("Zone Agents") = navMesh->GetCrowdAgentCount();
	}

	// movementInfo.PushDebug<AMFDoubleValue>("Delay") = m_Delay;

	auto& waypoints = movementInfo.PushDebug("Interpolated Waypoints");
	int i = 0;
	for (const auto& point : m_InterpolatedWaypoints) {
		waypoints.PushDebug("Waypoint " + std::to_string(++i)).PushDebug(point);
	}

	i = 0;
	auto& currentPath = movementInfo.PushDebug("Current Path");
	auto pathCopy = m_CurrentPath; // Copy to avoid modifying the original stack
	while (!pathCopy.empty()) {
		const auto& waypoint = pathCopy.top();
		currentPath.PushDebug("Waypoint " + std::to_string(++i)).PushDebug(waypoint.position);

		pathCopy.pop();
	}

	movementInfo.PushDebug<AMFStringValue>("Followed Target") = std::to_string(m_FollowedTarget);

	return true;
}

void MovementAIComponent::FollowTarget(const LWOOBJID target) {
	FollowTarget(target, 0.0f, 1.0f, true);
}

void MovementAIComponent::FollowTarget(const LWOOBJID target, const float radius, const float speed, const bool keepFollowing) {
	// The halt distance of an earlier follow with a radius goes with it
	if (m_FollowRadius > 0.0f && radius <= 0.0f) SetHaltDistance(0.0f);
	m_FollowRadius = radius;
	m_FollowSpeed = speed;
	m_KeepFollowing = keepFollowing;
	if (target == LWOOBJID_EMPTY) {
		m_FollowedTarget = target;
		return;
	}
	GameMessages::GetPosition getPos;
	if (!getPos.Send(target)) {
		LOG("Tried to follow target %llu but they don't exist", target);
		m_FollowedTarget = LWOOBJID_EMPTY;
		return;
	}

	m_FollowedTarget = target;
	if (radius > 0.0f) SetHaltDistance(radius);
	SetMaxSpeed(speed);
	m_CurrentSpeed = speed;
	SetDestination(getPos.pos);
}

void MovementAIComponent::ResumeFollow() {
	GameMessages::GetPosition getPos;
	if (!getPos.Send(m_FollowedTarget)) {
		LOG("Target %llu does not exist anymore to follow", m_FollowedTarget);
		m_FollowedTarget = LWOOBJID_EMPTY;
		return;
	}
	if (Vector3::DistanceSquared(m_Parent->GetPosition(), getPos.pos) <= m_FollowRadius * m_FollowRadius) return;
	if (LeftTether()) return;

	SetHaltDistance(m_FollowRadius);
	SetMaxSpeed(m_FollowSpeed);
	m_CurrentSpeed = m_FollowSpeed;
	SetDestination(getPos.pos);
}

void MovementAIComponent::Knockback(const NiPoint3& vector) {
	// Whatever we were walking to is forgotten, like a knocked back character losing its movement input
	m_PullingToPoint = false;
	Stop();

	const auto position = m_Parent->GetPosition();
	m_KnockbackStartHeight = position.y;

	auto* const controllablePhysics = m_Parent->GetComponent<ControllablePhysicsComponent>();
	const auto ground = [this](const NiPoint3& point) { return GetGroundHeight(point); };

	if (!m_Knockback.Start(position, vector)) {
		// Too weak to launch: just shoved along the ground
		SetPosition(dpKnockback::Nudge(position, vector, KNOCKBACK_MAX_DROP, ground));
		Game::entityManager->SerializeEntity(m_Parent);
		return;
	}

	SetPosition(m_Knockback.GetPosition());
	SetVelocity(m_Knockback.GetVelocity());
	if (controllablePhysics) controllablePhysics->SetIsOnGround(false);
	Game::entityManager->SerializeEntity(m_Parent);
}

void MovementAIComponent::UpdateKnockback(const float deltaTime) {
	auto* const controllablePhysics = m_Parent->GetComponent<ControllablePhysicsComponent>();

	auto gravity = Game::zoneManager ? Game::zoneManager->GetWorldConfig().peGravityValue : 0.0f;
	if (gravity <= 0.0f) gravity = DEFAULT_GRAVITY;
	if (controllablePhysics && controllablePhysics->GetGravityScale() > 0.0f) gravity *= controllablePhysics->GetGravityScale();

	const bool flying = m_Knockback.Step(deltaTime, gravity, [this](const NiPoint3& point) { return GetGroundHeight(point); });

	if (flying) {
		SetPosition(m_Knockback.GetPosition());
		SetVelocity(m_Knockback.GetVelocity());
		Game::entityManager->SerializeEntity(m_Parent);
		return;
	}

	// Landed: put it back on the navmesh so pathing picks up from a walkable spot
	auto landing = m_Knockback.GetPosition();
	if (dpWorld::IsLoaded()) landing = dpWorld::GetNavMesh()->NearestPoint(landing);
	SetPosition(landing);
	SetVelocity(NiPoint3Constant::ZERO);
	if (controllablePhysics) controllablePhysics->SetIsOnGround(true);
	m_SourcePosition = landing;
	m_NextWaypoint = landing;
	Game::entityManager->SerializeEntity(m_Parent);

	if (m_DestinationAfterKnockback) {
		const auto destination = *m_DestinationAfterKnockback;
		m_DestinationAfterKnockback.reset();
		if (!m_Paused) SetDestination(destination);
	}
}

float MovementAIComponent::GetGroundHeight(const NiPoint3& point) const {
	if (dpWorld::IsLoaded()) return dpWorld::GetNavMesh()->GetHeightAtPoint(point);
	return m_KnockbackStartHeight;
}

void MovementAIComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const int movementAIID = state.GetComponentID(eReplicaComponentType::MOVEMENT_AI);
	if (movementAIID > 0) {
		// Its row and the level's wanderRadius load in the component
		entity.AddComponent<MovementAIComponent>(movementAIID, MovementAIInfo{});
	} else if (state.GetComponentID(eReplicaComponentType::PET) > 0 || state.GetComponentID(eReplicaComponentType::BASE_COMBAT_AI) > 0 && BaseCombatAIComponent::TetherSpeedOf(state.GetComponentID(eReplicaComponentType::BASE_COMBAT_AI)) > 0) {
		MovementAIInfo moveInfo{
			.movementType = "",
			.wanderRadius = 16,
			.wanderSpeed = 2.5f,
			.wanderChance = 0,
			.wanderDelayMin = 2,
			.wanderDelayMax = 5,
		};

		entity.AddComponent<MovementAIComponent>(-1, moveInfo);
	} else if (state.addsMovementAI) {
		// ApplyMovementAiIfNeeded: a scripted object or one with an attached path has one (id 0: no row)
		entity.AddComponent<MovementAIComponent>(0, MovementAIInfo{});
	}
}

bool MovementAIComponent::MsgStopPathing(GameMessages::StopPathing& msg) {
	EndScriptMover(false);
	Stop();
	return true;
}

bool MovementAIComponent::MsgFollowWaypoints(GameMessages::FollowWaypoints& msg) {
	EndScriptMover(false);
	if (msg.bPaused) {
		Pause();
	} else if (msg.bUseNewPath) {
		if (!msg.newPathName.empty()) SetPath(msg.newPathName, static_cast<uint32_t>(std::max(msg.newStartingPoint, 0)));
	} else if (IsPaused()) {
		Resume();
	} else if (AtFinalWaypoint()) {
		const auto path = m_Parent->GetVarAsString(u"attached_path");
		if (!path.empty()) SetPath(path, 0);
	}
	return true;
}

bool MovementAIComponent::MsgSetPathingSpeed(GameMessages::SetPathingSpeed& msg) {
	SetCurrentSpeed(msg.speed);
	return true;
}

bool MovementAIComponent::MsgContinueWaypoints(GameMessages::ContinueWaypoints& msg) {
	ContinueWaypoints();
	return true;
}

bool MovementAIComponent::MsgSetTetherPoint(GameMessages::SetTetherPoint& msg) {
	m_TetherPoint = msg.tetherPt;
	m_TetherRadius = msg.radius;
	return true;
}

bool MovementAIComponent::IsWithinTether() const {
	if (m_TetherRadius <= 2.0f) return true;
	return Vector3::DistanceSquared(m_Parent->GetPosition(), m_TetherPoint) < m_TetherRadius * m_TetherRadius;
}

bool MovementAIComponent::LeftTether() {
	if (IsWithinTether()) return false;
	m_FollowedTarget = LWOOBJID_EMPTY;
	m_ScriptMover.clear();
	Stop();
	GameMessages::LeftTetherRadius left;
	left.target = m_Parent->GetObjectID();
	m_Parent->HandleMsg(left);
	return true;
}

bool MovementAIComponent::MsgStopMoving(GameMessages::StopMoving& msg) {
	EndScriptMover(false);
	Stop();
	return true;
}

void MovementAIComponent::EndScriptMover(const bool arrived) {
	if (m_ScriptMover.empty()) return;
	const auto pathType = std::move(m_ScriptMover);
	m_ScriptMover.clear();
	if (pathType == "GoTo") SetHaltDistance(0.0f);
	if (arrived) {
		GameMessages::Arrived msg;
		msg.target = m_Parent->GetObjectID();
		msg.pathType = pathType;
		m_Parent->HandleMsg(msg);
	} else {
		GameMessages::Cancelled msg;
		msg.target = m_Parent->GetObjectID();
		msg.pathType = pathType;
		m_Parent->HandleMsg(msg);
	}
}

bool MovementAIComponent::MsgGoTo(GameMessages::GoTo& msg) {
	EndScriptMover(false);
	FollowTarget(LWOOBJID_EMPTY);
	m_ScriptMover = "GoTo";
	SetHaltDistance(std::max(msg.stopDistance, 0.0f));
	SetMaxSpeed(msg.speed);
	SetDestination(msg.targetPos);
	return true;
}

bool MovementAIComponent::MsgFollowTarget(GameMessages::FollowTarget& msg) {
	EndScriptMover(false);
	FollowTarget(msg.targetID, msg.radius, msg.speed, msg.keepFollowing);
	msg.bValidPathFound = m_FollowedTarget != LWOOBJID_EMPTY;
	if (msg.bValidPathFound) m_ScriptMover = "FollowTarget";
	return true;
}

bool MovementAIComponent::MsgSetCurrentPath(GameMessages::SetCurrentPath& msg) {
	if (msg.pathName.empty()) return true;
	SetPath(msg.pathName, msg.startPoint < 0 ? 0 : static_cast<uint32_t>(msg.startPoint));
	return true;
}
