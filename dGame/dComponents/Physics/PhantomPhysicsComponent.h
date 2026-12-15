/*
 * Darkflame Universe
 * Copyright 2018
 */

#pragma once

#include "NiPoint3.h"
#include "NiQuaternion.h"
#include "BitStream.h"
#include <vector>
#include "eReplicaComponentType.h"
#include "PhysicsComponent.h"

struct ObjectLoadState;

class Entity;
class dpEntity;

namespace GameMessages {
	struct GetObjectsInPhysicsBounds;
	struct ActivatePhysics;
}
enum class ePhysicsEffectType : uint32_t ;
enum class eReplicaComponentType : uint32_t;

/**
 * Allows the creation of phantom physics for an entity: a physics object that is generally invisible but can be
 * collided with using various shapes to detect collision on certain points in the map. Generally these are used to
 * trigger gameplay events, for example the bus in Avant Gardens that moves around when the player touches its physics
 * body. Optionally this object can also have effects, like the fans in AG.
 */
class PhantomPhysicsComponent final : public PhysicsComponent {
public:
	void OnPhysicsReady() override { SendPhysicsComponentReady(true); }
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PHANTOM_PHYSICS;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	PhantomPhysicsComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;
	~PhantomPhysicsComponent() override;
	void Run(float deltaTime) override;
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Sets the direction this physics object is pointed at
	 * @param pos the direction to set
	 */
	void SetDirection(const NiPoint3& pos);

	/**
	 * Returns the direction this physics object is pointed at
	 * @return the direction this physics object is pointed at
	 */
	const NiPoint3& GetDirection() const { return m_Direction; }

	/**
	 * Returns the multiplier by which the direction coordinates are multiplied
	 * @return the multiplier by which the direction coordinates are multiplied
	 */
	float GetDirectionalMultiplier() const { return m_DirectionalMultiplier; }

	/**
	 * Sets the multiplier by which direction coordinates are multiplied
	 * @param mul the multiplier to set
	 */
	void SetDirectionalMultiplier(float mul);

	/**
	 * Returns whether or not there's currently an effect active
	 * @return true if there's an effect active, false otherwise
	 */
	bool GetPhysicsEffectActive() const { return m_IsPhysicsEffectActive; }

	/**
	 * Sets whether or not there's a physics effect active
	 * @param val whether or not there's an effect active
	 */
	void SetPhysicsEffectActive(bool val) { m_IsPhysicsEffectActive = val; m_EffectInfoDirty = true; }

	/**
	 * Sets the position of this physics object
	 * @param pos the position to set
	 */
	void SetPosition(const NiPoint3& pos) override;

	/**
	 * Sets the rotation of this physics object
	 * @param rot the rotation to set
	 */
	void SetRotation(const NiQuaternion& rot) override;

	/**
	 * Returns the effect that's currently active, defaults to 0
	 * @return the effect that's currently active
	 */
	ePhysicsEffectType GetEffectType() const { return m_EffectType; }

	/**
	 * Sets the effect that's currently active
	 * @param type the effect to set
	 */
	void SetEffectType(ePhysicsEffectType type);

	/**
	 * Returns the Physics entity for the component
	 * @return Physics entity for the component
	 */

	dpEntity* GetdpEntity() const { return m_dpEntity; }

	/**
	 * Switches the volume on or off (the ActivatePhysics trigger command; the client activates or deactivates
	 * the physics component the same way). Whatever was inside leaves when it is switched off.
	 */
	void SetPhysicsActive(bool active);

	bool GetPhysicsActive() const { return m_PhysicsActive; }

	/**
	 * Spawns an object at each of the vertices for debugging purposes
	 */
	void SpawnVertices() const;

	/**
	 * The distances the effect scales between; written only once one of them is set.
	 * LWOPhantomPhysicsComponent::Deserialize keeps the least of the min and 1, and a max of at least that.
	 */
	void SetMin(float min);
	void SetMax(float max);

	/**
	 * A trigger's SetPhysicsVolumeEffect: type, amount, direction x, y, z, use distance, min, max
	 */
	void SetVolumeEffect(std::vector<std::string> args);

	/**
	 * SetPhysicsVolumeEffect: the effect, its amount and direction (a zero direction keeps the old one), on now or
	 * not, and the distances it scales between when distanceBased
	 */
	void SetVolumeEffect(ePhysicsEffectType type, float amount, const NiPoint3& direction, bool activate,
		bool distanceBased, float minDistance, float maxDistance);

	// An effect type by name, any case: push, attract, repulse, gravity (or gravity_scale), friction; else push
	static ePhysicsEffectType EffectTypeFromName(std::string name);

private:
	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// The objects inside the volume now, in ascending object ID order
	bool MsgGetObjectsInPhysicsBounds(GameMessages::GetObjectsInPhysicsBounds& msg);
	// ActivatePhysics: the volume on or off (SetPhysicsActive)
	bool MsgActivatePhysics(GameMessages::ActivatePhysics& msg);

	/**
	 * A scale to apply to the size of the physics object
	 */
	float m_Scale;

	/**
	 * Whether or not the effect has changed and needs to be serialized
	 */
	bool m_EffectInfoDirty;

	/**
	 * Whether or not there's currently a physics effect active
	 */
	bool m_IsPhysicsEffectActive;

	/**
	 * The physics effect that's currently active, defaults to 0
	 */
	ePhysicsEffectType m_EffectType;

	/**
	 * A scaling multiplier to add to the directional vector
	 */
	float m_DirectionalMultiplier;

	bool m_MinMax;
	float m_Min;
	float m_Max;

	/**
	 * Whether or not this physics object is pointed in some direction
	 */
	bool m_IsDirectional;

	/**
	 * The direction this physics object is pointed in, if any
	 */
	NiPoint3 m_Direction;

	/**
	 * The parent entity of this component
	 */
	dpEntity* m_dpEntity;

	// Whether m_dpEntity is in the physics world
	bool m_PhysicsActive = true;

	// Where the volume's shape sits from the object's position, along the object's right, up and forward: the shape
	// of a known asset (PhysicsComponent's known boxes) is not centred on the object. It moves and turns with the object.
	NiPoint3 m_ShapeOffset{};

	// The volume's position in the world: the object's position with the shape's offset
	NiPoint3 ShapePosition() const;

	/**
	 * Whether or not this physics object represents an object that updates the respawn pos of an entity that crosses it
	 */
	bool m_IsRespawnVolume = false;

	/**
	 * If this is a respawn volume, the exact position an entity will respawn
	 */
	NiPoint3 m_RespawnPos;

	/**
	 * If this is a respawn volume, the exact rotation an entity will respawn
	 */
	NiQuaternion m_RespawnRot = QuatUtils::IDENTITY;
};
