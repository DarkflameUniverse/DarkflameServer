#include "MovementAIComponent.h"

#include <algorithm>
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
#include "DestroyableComponent.h"

namespace {
	/**
	 * Cache of all lots and their respective speeds
	 */
	std::map<LOT, float> m_PhysicsSpeedCache;

	// Each LOT's crowd agent radius and height
	std::map<LOT, std::pair<float, float>> m_CrowdShapeCache;
	constexpr float DEFAULT_CROWD_RADIUS = 0.5f;
	constexpr float DEFAULT_CROWD_HEIGHT = 2.0f;

	// How long an entity waits before asking the crowd for an agent again when the navmesh had no room or no spot
	constexpr float CROWD_RETRY_DELAY = 5.0f;

	// A standing entity's agent further than this from it (pushed, or the entity was moved) is put back on it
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

	//Try and fix the insane values:
	if (m_Info.wanderRadius > 5.0f) m_Info.wanderRadius *= 0.5f;
	if (m_Info.wanderRadius > 8.0f) m_Info.wanderRadius = 8.0f;
	if (m_Info.wanderSpeed > 0.5f) m_Info.wanderSpeed *= 0.5f;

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

	SetPath(m_Parent->GetVarAsString(u"attached_path"));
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

	// The agent's crowd is gone (another navmesh): the agent went with it
	if (m_CrowdAgent >= 0 && !GetCrowdNavMesh()) {
		m_CrowdAgent = -1;
		DropCrowdAgent();
	}
	if (!hasCrowd) return;

	// A smashed entity is no obstacle; it gets an agent again once it is back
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

	// Standing, or moved by something other than the crowd: the agent stays where the entity is
	if (!m_CrowdMoving || m_Paused || m_PullingToPoint) {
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

void MovementAIComponent::SetPath(const std::string pathName) {
	m_Path = Game::zoneManager->GetZone()->GetPath(pathName);
	if (!pathName.empty()) LOG("WARNING: %s path %s", m_Path ? "Found" : "Failed to find", pathName.c_str());
	if (!m_Path) return;
	SetMaxSpeed(1);
	SetCurrentSpeed(m_BaseSpeed);
	SetPath(m_Path->pathWaypoints);
}

void MovementAIComponent::Pause() {
	if (m_Paused) return;
	m_Paused = true;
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
	SetVelocity(m_SavedVelocity);
	SetRotation(QuatUtils::LookAt(m_Parent->GetPosition(), m_NextWaypoint));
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

void MovementAIComponent::Update(const float deltaTime) {
	UpdateCrowdAgent(deltaTime);

	if (m_Paused) return;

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

	// Are we done?
	if (AtFinalWaypoint()) return;

	if (m_HaltDistance > 0) {
		// Prevent us from hugging the target
		if (Vector3::DistanceSquared(ApproximateLocation(), GetDestination()) < std::pow(m_HaltDistance, 2)) {
			Stop();
			return;
		}
	}

	if (m_CrowdMoving) {
		const bool arrived = StepCrowdMove(deltaTime);
		if (!arrived) {
			// As below: an idle path follower carries its home along
			const bool idleNotResetting = m_Path && m_BaseCombatAI && m_BaseCombatAI->GetState() == AiState::idle && !m_BaseCombatAI->GetOutOfCombat() && !m_BaseCombatAI->GetIsTethering();
			if (idleNotResetting) m_BaseCombatAI->SetStartingPosition(m_Parent->GetPosition());
			return;
		}

		// At the end of the crowd walk: from here on it arrives at its last waypoint as a walk alone does
		m_SourcePosition = m_Parent->GetPosition();
		m_NextWaypoint = m_SourcePosition;
		m_PathIndex = static_cast<uint32_t>(m_InterpolatedWaypoints.size());
		m_TimeToTravel = 0.0f;
		m_TimeTravelled = 0.0f;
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

			const auto speed = m_CurrentSpeed * m_BaseSpeed; // scale speed based on base speed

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
			const auto waypointNum = m_IsBounced ? m_CurrentPath.size() : m_CurrentPathWaypointCount - m_CurrentPath.size() - 1;
			RunWaypointCommands(waypointNum);
			if (m_CurrentPath.empty()) {
				if (m_Path) {
					if (m_Path->pathBehavior == PathBehavior::Loop) {
						SetPath(m_Path->pathWaypoints);
					} else if (m_Path->pathBehavior == PathBehavior::Bounce) {
						m_IsBounced = !m_IsBounced;
						std::vector<PathWaypoint> waypoints = m_Path->pathWaypoints;
						if (m_IsBounced) std::ranges::reverse(waypoints);
						SetPath(waypoints);
					} else if (m_Path->pathBehavior == PathBehavior::Once) {
						// In this case we intended to follow a path and once we've followed it we camp there, otherwise we'd just wander home again.
						Stop();
						return;
					}
				} else {
					Stop();
					if (m_FollowedTarget != LWOOBJID_EMPTY) {
						GameMessages::GetPosition getPos;
						if (!getPos.Send(m_FollowedTarget)) {
							LOG("Target %llu does not exist anymore to follow", m_FollowedTarget);
							m_FollowedTarget = LWOOBJID_EMPTY;
						} else {
							SetDestination(getPos.pos);
						}
					}
					return;
				}
			} else {
				SetDestination(m_CurrentPath.top().position);

				m_CurrentPath.pop();
			}
		} else {
			Stop();
		}
	}

	Game::entityManager->SerializeEntity(m_Parent);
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
	Stop();

	m_PullingToPoint = true;
	m_PullPoint = point;
}

void MovementAIComponent::SetPath(std::vector<PathWaypoint> path) {
	if (path.empty()) return;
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
	return currentSpeed * m_BaseSpeed;
}

bool MovementAIComponent::StartCrowdMove() {
	const bool wasMoving = m_CrowdMoving;
	m_CrowdMoving = false;
	m_CrowdFinalApproach = false;
	if (m_InterpolatedWaypoints.empty() || m_Acceleration <= 0.0f || m_BaseSpeed <= 0.0f) return false;

	// The agent, where the entity stands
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
		// The agent stands until the next walk starts
		StopCrowdMove();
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

void MovementAIComponent::RunWaypointCommands(uint32_t waypointNum) {
	m_Parent->GetScript()->OnWaypointReached(m_Parent, waypointNum);

	if (!m_Path || waypointNum >= m_Path->pathWaypoints.size()) return;
	const auto& commands = m_Path->pathWaypoints[waypointNum].commands;
	for (const auto& [command, data] : commands) {
		LOG_DEBUG("%s %s %s", StringifiedEnum::ToString(command).data(), m_Path->pathName.c_str(), data.c_str());
		const auto dataSplit = GeneralUtils::SplitString(data, ',');
		switch (command) {
		case eWaypointCommandType::INVALID: break;
		case eWaypointCommandType::BOUNCE: break;
		case eWaypointCommandType::STOP: Pause(); break;
		case eWaypointCommandType::GROUP_EMOTE: break;
		case eWaypointCommandType::SET_VARIABLE: break; // Empty in the client
		case eWaypointCommandType::CAST_SKILL: {
			const auto skill = GeneralUtils::TryParse<uint32_t>(data);
			if (skill) {
				auto* const skillComponent = m_Parent->GetComponent<SkillComponent>();
				if (skillComponent) skillComponent->CastSkill(skill.value());
			}
			break;
		}
		case eWaypointCommandType::EQUIP_INVENTORY: {
			auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
			if (inventoryComponent) {
				// items should always exist
				auto* const item = inventoryComponent->GetInventory(eInventoryType::ITEMS)->FindItemBySlot(0);
				if (item) inventoryComponent->EquipItem(item);
			}
			break;
		}
		case eWaypointCommandType::UNEQUIP_INVENTORY: {
			auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
			if (inventoryComponent) {
				// items should always exist
				auto* const item = inventoryComponent->GetInventory(eInventoryType::ITEMS)->FindItemBySlot(0);
				if (item) inventoryComponent->UnEquipItem(item);
			}
			break;
		}
		case eWaypointCommandType::DELAY: {
			// 	Pause(GeneralUtils::TryParse<float>(data).value_or(0.0f));
			break;
		}
		case eWaypointCommandType::EMOTE: {
			// m_Delay = RenderComponent::GetAnimationTime(m_Parent, data);
			// const auto emoteID = GeneralUtils::TryParse<uint32_t>(data);
			// if (emoteID) GameMessages::SendPlayEmote(m_Parent->GetObjectID(), emoteID.value(), LWOOBJID_EMPTY, UNASSIGNED_SYSTEM_ADDRESS);
			break;
		}
		case eWaypointCommandType::TELEPORT: break;
		case eWaypointCommandType::PATH_SPEED: m_BaseSpeed = GetBaseSpeed(m_Parent->GetLOT()) * GeneralUtils::TryParse<float>(data).value_or(1.0f); break;
		case eWaypointCommandType::REMOVE_NPC: break;
		case eWaypointCommandType::CHANGE_WAYPOINT: SetPath(dataSplit[0]); break;
		case eWaypointCommandType::DELETE_SELF: break;
		case eWaypointCommandType::KILL_SELF: m_Parent->Smash(); break;
		case eWaypointCommandType::SPAWN_OBJECT: break;
		case eWaypointCommandType::PLAY_SOUND: break;
		}
	}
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
	SetMaxSpeed(1.0f);
	m_CurrentSpeed = 1.0f;
	SetDestination(getPos.pos);
}
