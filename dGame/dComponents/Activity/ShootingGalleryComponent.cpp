#include "ShootingGalleryComponent.h"
#include "ScriptComponent.h"
#include "EntityManager.h"
#include "ScriptedActivityComponent.h"
#include "ActivityMessages.h"
#include "EffectsMessages.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "WorldConfig.h"

#include <cmath>

namespace {
	// A config point: the three numbers with character 31 between them; 0, 0, 0 without one
	NiPoint3 ConfigPoint(const Entity& entity, const std::u16string& key) {
		const auto parts = GeneralUtils::SplitString(entity.GetVarAsString(key), '\x1f');
		return GeneralUtils::TryParse<NiPoint3>(parts).value_or(NiPoint3Constant::ZERO);
	}
}

ShootingGalleryComponent::ShootingGalleryComponent(Entity* parent, const int32_t componentID) : ActivityComponent(parent, componentID) {
	RegisterMsg(&ShootingGalleryComponent::MsgUpdateShootingGalleryRotation);
	RegisterMsg(&ShootingGalleryComponent::MsgShootingGalleryFire);
	RegisterMsg(&ShootingGalleryComponent::MsgMessageBoxRespond);
	RegisterMsg(&ShootingGalleryComponent::MsgSetShootingGalleryParams);
	RegisterMsg(&ShootingGalleryComponent::MsgCalculateFiringParameters);
}

void ShootingGalleryComponent::LoadConfigData() {
	ActivityComponent::LoadConfigData();
	m_StaticParams.cameraPosition = ConfigPoint(*m_Parent, u"activity_camera_pos");
	m_StaticParams.cameraLookatPosition = ConfigPoint(*m_Parent, u"activity_camera_lookat_pos");
}

void ShootingGalleryComponent::SetStaticParams(const StaticShootingGalleryParams& params) {
	m_StaticParams = params;
}

void ShootingGalleryComponent::SetDynamicParams(const DynamicShootingGalleryParams& params) {
	m_DynamicParams = params;
	m_Dirty = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void ShootingGalleryComponent::SetCurrentPlayerID(const LWOOBJID playerID) {
	m_CurrentPlayerID = playerID;
	if (playerID != LWOOBJID_EMPTY) AddActivityPlayerData(playerID);
	m_Dirty = true;
}

void ShootingGalleryComponent::RemoveCurrentPlayer() {
	if (m_CurrentPlayerID != LWOOBJID_EMPTY) RemoveActivityPlayerData(m_CurrentPlayerID);
	m_CurrentPlayerID = LWOOBJID_EMPTY;
	m_Dirty = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void ShootingGalleryComponent::SetAim(const float angle, const NiPoint3& facing, const NiPoint3& muzzlePosition) {
	m_DynamicParams.cannonAngle = angle;
	m_DynamicParams.facing = facing;
	m_DynamicParams.cameraBarrelOffset = muzzlePosition;
	m_Dirty = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void ShootingGalleryComponent::Serialize(RakNet::BitStream& outBitStream, bool isInitialUpdate) {
	// Live wrote the activity's players (with their values) only together with the aim block below: both, or neither
	// (992 and 219 live updates), whenever either changed
	const bool dirty = m_Dirty || GetDirtyActivityInfo() || isInitialUpdate;
	outBitStream.Write(dirty);
	if (dirty) WriteActivityPlayers(outBitStream);

	if (isInitialUpdate) {
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetX());
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetY());
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetZ());

		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetX());
		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetY());
		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetZ());
	}

	outBitStream.Write(dirty);
	if (dirty) {
		outBitStream.Write<double_t>(m_DynamicParams.cannonVelocity);
		outBitStream.Write<double_t>(m_DynamicParams.cannonRefireRate);
		outBitStream.Write<double_t>(m_DynamicParams.cannonMinDistance);

		outBitStream.Write<float_t>(m_DynamicParams.cameraBarrelOffset.GetX());
		outBitStream.Write<float_t>(m_DynamicParams.cameraBarrelOffset.GetY());
		outBitStream.Write<float_t>(m_DynamicParams.cameraBarrelOffset.GetZ());

		outBitStream.Write<float_t>(m_DynamicParams.cannonAngle);

		outBitStream.Write<float_t>(m_DynamicParams.facing.GetX());
		outBitStream.Write<float_t>(m_DynamicParams.facing.GetY());
		outBitStream.Write<float_t>(m_DynamicParams.facing.GetZ());

		// Live wrote a placeholder, not the player, as the cannon's user while one was in it (461 of 497 live updates;
		// the real player 35 times, with no rule found) and 0 without one
		outBitStream.Write<LWOOBJID>(m_CurrentPlayerID != LWOOBJID_EMPTY ? SERIALIZED_USER_IN_USE : LWOOBJID_EMPTY);
		outBitStream.Write<float_t>(m_DynamicParams.cannonTimeout);
		outBitStream.Write<float_t>(m_DynamicParams.cannonFOV);
		if (!isInitialUpdate) {
			m_Dirty = false;
			ClearDirtyActivityInfo();
		}
	}
}

namespace {
	// Whether the message comes from the player in the cannon (a server-internal send always does)
	bool FromThePlayerInTheCannon(const bool fromClient, const Entity* const sender, const LWOOBJID currentPlayer) {
		if (!fromClient) return true;
		const auto* const player = Game::entityManager->GetEntity(currentPlayer);
		return player && player == sender;
	}
}

bool ShootingGalleryComponent::MsgUpdateShootingGalleryRotation(GameMessages::NetGameMsgEvent<GameMessages::UpdateShootingGalleryRotation>& event) {
	// Only the player in the cannon aims it
	if (!FromThePlayerInTheCannon(event.IsFromClient(), event.sender, m_CurrentPlayerID)) return false;
	SetAim(event.msg.angle, event.msg.facing, event.msg.muzzlePos);
	return true;
}

bool ShootingGalleryComponent::MsgShootingGalleryFire(GameMessages::NetGameMsgEvent<GameMessages::ShootingGalleryFire>& event) {
	// Only the player in the cannon fires it
	if (!FromThePlayerInTheCannon(event.IsFromClient(), event.sender, m_CurrentPlayerID)) return false;
	ScriptComponent::Forward(*m_Parent, event);
	return true;
}

bool ShootingGalleryComponent::MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event) {
	// Only the player in the cannon answers its boxes. The client's component acts on them itself (the start box
	// sends its RequestActivityEnter, the stop box its RequestActivityExit), so the server has nothing more to do: the
	// scripts' own boxes (retry, exit) are the zone control's
	if (!event.IsFromClient() || !FromThePlayerInTheCannon(true, event.sender, m_CurrentPlayerID)) return false;
	return event.msg.identifier == u"Shooting_Gallery_Start" || event.msg.identifier == u"Shooting_Gallery_Stop";
}

bool ShootingGalleryComponent::MsgSetShootingGalleryParams(GameMessages::SetShootingGalleryParams& msg) {
	auto params = m_DynamicParams;
	params.cannonVelocity = msg.projectileVelocity;
	params.cannonRefireRate = msg.cooldown;
	params.cannonMinDistance = msg.minDistance;
	params.cameraBarrelOffset = msg.muzzlePosOffset;
	params.cannonTimeout = msg.timeLimit;
	params.cannonFOV = msg.cameraFOV;
	m_PlayerPosOffset = msg.playerPosOffset;
	m_UseLeaderboards = msg.bUseLeaderboards;
	SetDynamicParams(params);
	return true;
}

std::optional<NiPoint3> ShootingGalleryComponent::BallisticVelocity(const NiPoint3& start, const NiPoint3& target, const float speed, const float gravity, const bool highArc) {
	if (speed <= 0.0f || gravity <= 0.0f) return std::nullopt;
	const float dx = target.x - start.x;
	const float dz = target.z - start.z;
	const float dy = target.y - start.y;
	const float horizontal = std::sqrt(dx * dx + dz * dz);
	if (horizontal < 0.001f) return std::nullopt;
	const float speed2 = speed * speed;
	const float discriminant = speed2 * speed2 - gravity * (gravity * horizontal * horizontal + 2.0f * dy * speed2);
	if (discriminant < 0.0f) return std::nullopt;
	const float root = std::sqrt(discriminant);
	const float angle = std::atan((speed2 + (highArc ? root : -root)) / (gravity * horizontal));
	const float along = speed * std::cos(angle) / horizontal;
	return NiPoint3(dx * along, speed * std::sin(angle), dz * along);
}

// Behaviour inferred from the client: the shot leaves the muzzle at the cannon's velocity. The gravity is the zone's
// physics gravity (WorldConfig), as the rest of the server uses it.
bool ShootingGalleryComponent::MsgCalculateFiringParameters(GameMessages::CalculateFiringParameters& msg) {
	// The muzzle offset turns with the aim when there is one, else with the object
	const auto& facing = m_DynamicParams.facing;
	const NiQuaternion turn = (facing.x != 0.0f || facing.z != 0.0f)
		? QuatUtils::LookAt(NiPoint3Constant::ZERO, facing) : m_Parent->GetRotation();
	const auto& offset = m_DynamicParams.cameraBarrelOffset;
	const glm::vec3 turned = turn * glm::vec3(offset.x, offset.y, offset.z);
	msg.outSpawnPos = m_Parent->GetPosition() + NiPoint3(turned.x, turned.y, turned.z);

	float gravity = Game::zoneManager ? Game::zoneManager->GetWorldConfig().peGravityValue : 0.0f;
	if (gravity <= 0.0f) gravity = DEFAULT_GRAVITY;
	msg.outVelVector = BallisticVelocity(msg.outSpawnPos, msg.targetPos, static_cast<float>(m_DynamicParams.cannonVelocity), gravity, msg.bUseHighArc)
		.value_or(NiPoint3Constant::ZERO);
	return true;
}
