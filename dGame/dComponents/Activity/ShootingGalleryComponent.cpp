#include "ShootingGalleryComponent.h"
#include "EntityManager.h"
#include "ScriptedActivityComponent.h"

ShootingGalleryComponent::ShootingGalleryComponent(Entity* parent, const int32_t componentID) : ActivityComponent(parent, componentID) {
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
	// The activity's players with their values; live wrote them with every serialization of the cannon
	outBitStream.Write<bool>(true);
	WriteActivityPlayers(outBitStream);

	if (isInitialUpdate) {
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetX());
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetY());
		outBitStream.Write<float_t>(m_StaticParams.cameraPosition.GetZ());

		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetX());
		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetY());
		outBitStream.Write<float_t>(m_StaticParams.cameraLookatPosition.GetZ());
	}

	outBitStream.Write<bool>(m_Dirty || isInitialUpdate);
	if (m_Dirty || isInitialUpdate) {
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

		outBitStream.Write<LWOOBJID>(m_CurrentPlayerID);
		outBitStream.Write<float_t>(m_DynamicParams.cannonTimeout);
		outBitStream.Write<float_t>(m_DynamicParams.cannonFOV);
		if (!isInitialUpdate) m_Dirty = false;
	}
}

