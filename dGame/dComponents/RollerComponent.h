#ifndef ROLLERCOMPONENT_H
#define ROLLERCOMPONENT_H

#include "BitStream.h"
#include "Component.h"
#include "NiPoint3.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"
#include "ActivityMessages.h"
#include "GameMessages.h"
#include "ObjectMessages.h"

/**
 * Roller (a projectile launcher a player fires from: LOTs 2714, 13951, the Castle Defense catapult 16641), as the
 * client's LWORollerComponent makes it from the registry. Its construction carries the activity camera and the
 * projectile skill.
 *
 * A player using it sits in it (it is possessed) and fires its projectile skill wherever they aim (the client casts
 * the active projectile skill from the launcher). The skill comes from the launcher's skill load out
 * (ProjectileLauncherComponent): its script picks the level (GetActiveSkillLoadLevel), whose skill set the player
 * gets for the launcher (UseSkillSet) and whose first skill is the one fired (SetActiveProjectileSkill). The user's
 * client is told it uses the launcher (UseLauncher, StartLauncher); its aim comes back every 0.2 seconds
 * (UpdateProjectileLauncherRotation) and goes to everyone else in the launcher's updates. Leaving
 * (RequestActivityExit, or getting off it any other way) ends the use for everyone (ActivityExit).
 */
class RollerComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::ROLLER;

	// The projectile skill the client's constructor starts with (LWORollerComponent::Initialize)
	static constexpr uint32_t DEFAULT_PROJECTILE_SKILL = 1348;

	RollerComponent(Entity* parent, int32_t componentID);

	// The level's activity_camera_pos and activity_camera_lookat_pos (LWORollerComponent::LoadConfigData);
	// both stay at the origin without the key, as in the client
	void LoadConfigData() override;

	// LWORollerComponent::Deserialize reads on construction: the camera position and what it looks at
	// (3 floats each) and the projectile skill (u32). Then, in constructions and updates alike, a flag in front of the
	// block about the player using it: the projectile velocity, the cooldown (milliseconds) and the minimum distance
	// (doubles), the muzzle position (3 floats), the angle to fire (a float), the facing (3 floats), the user (u64) and
	// the camera's field of view (a float). The block is in a construction while someone uses it, and in an update
	// when it changed.
	void Serialize(RakNet::BitStream& outBitStream, const bool isConstruction) override;

	const NiPoint3& GetCameraPosition() const { return m_CameraPosition; }
	const NiPoint3& GetCameraLookAt() const { return m_CameraLookAt; }
	uint32_t GetProjectileSkill() const { return m_ProjectileSkill; }
	LWOOBJID GetUserID() const { return m_UserID; }
	int32_t GetSkillSetID() const { return m_SkillSetID; }
	float GetCameraFOV() const { return m_CameraFOV; }
	float GetCooldown() const { return m_Cooldown; }
	const NiPoint3& GetPlayerPosOffset() const { return m_PlayerPosOffset; }
	const NiPoint3& GetFacing() const { return m_Facing; }
	const NiPoint3& GetMuzzlePosition() const { return m_MuzzlePosition; }
	float GetAngleToFire() const { return m_AngleToFire; }

	// A player starts using it: they sit in it, get its skill set and fire its projectile skill. False if they can't
	// (someone else uses it, they possess something already, or they fail its CheckPrecondition).
	bool StartUse(Entity& user);
	// The user leaves it: everyone is told, the skill set goes and the user gets off it
	void EndUse();
	// Its possessor got off it (however they did): the use ends for everyone
	void OnPossessorLeft();

	bool OnRequestUse(GameMessages::RequestUseEvent& event);
	bool MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event);
	bool MsgShootingGalleryFire(GameMessages::NetGameMsgEvent<GameMessages::ShootingGalleryFire>& event);
	bool MsgUpdateProjectileLauncherRotation(GameMessages::NetGameMsgEvent<GameMessages::UpdateProjectileLauncherRotation>& event);
	bool MsgSetProjectileLauncherParams(GameMessages::SetProjectileLauncherParams& params);

private:
	// Whether the message comes from the user's client (a server-internal send always does)
	bool FromTheUser(bool fromClient, const Entity* sender) const;

	NiPoint3 m_CameraPosition = NiPoint3Constant::ZERO;
	NiPoint3 m_CameraLookAt = NiPoint3Constant::ZERO;
	uint32_t m_ProjectileSkill = DEFAULT_PROJECTILE_SKILL;

	LWOOBJID m_UserID = LWOOBJID_EMPTY;
	// The skill set the user got from the skill load out (0: none)
	int32_t m_SkillSetID = 0;

	// SetProjectileLauncherParams
	NiPoint3 m_PlayerPosOffset = NiPoint3Constant::ZERO;
	float m_ProjectileVelocity = 0.0f;
	float m_Cooldown = 0.0f;
	float m_MinDistance = 0.0f;
	float m_CameraFOV = 0.0f;

	// The user's aim
	NiPoint3 m_MuzzlePosition = NiPoint3Constant::ZERO;
	NiPoint3 m_Facing = NiPoint3Constant::ZERO;
	float m_AngleToFire = 0.0f;

	bool m_DirtyUse = false;
};

#endif // ROLLERCOMPONENT_H
