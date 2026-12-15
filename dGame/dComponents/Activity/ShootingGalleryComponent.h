#pragma once
#include <optional>
#include "dCommonVars.h"
#include "NiPoint3.h"
#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"
#include "ActivityComponent.h"

namespace GameMessages {
	struct UpdateShootingGalleryRotation;
	struct ShootingGalleryFire;
	struct MessageBoxRespond;
	struct SetShootingGalleryParams;
	struct CalculateFiringParameters;
}

/**
 * Parameters for the shooting gallery that change during playtime
 */
struct DynamicShootingGalleryParams {

	/**
	 * The distance from the camera to the barrel
	 */
	Vector3 cameraBarrelOffset;

	/**
	 * The area the barrel is looking at
	 */
	Vector3 facing;

	/**
	 * The velocity of the cannonballs
	 */
	double_t cannonVelocity;

	/**
	 * The max firerate of the cannon
	 */
	double_t cannonRefireRate;

	/**
	 * The min distance the cannonballs traverse
	 */
	double_t cannonMinDistance;

	/**
	 * The angle at which the cannon is shooting
	 */
	float_t cannonAngle;

	/**
	 * The timeout between cannon shots
	 */
	float_t cannonTimeout;

	/**
	 * The FOV while in the canon
	 */
	float_t cannonFOV;
};

/**
 * Parameters for the shooting gallery that don't change over time
 */
struct StaticShootingGalleryParams {

	/**
	 * The position of the camera
	 */
	Vector3 cameraPosition;

	/**
	 * The position that the camera is looking at
	 */
	Vector3 cameraLookatPosition;
};

/**
 * A very ancient component that was used to guide shooting galleries, it's still kind of used but a lot of logic is
 * also in the related scripts.
 */
class ShootingGalleryComponent final : public ActivityComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SHOOTING_GALLERY;

	explicit ShootingGalleryComponent(Entity* parent, const int32_t componentID);
	// The activity's config, then the camera: the object's activity_camera_pos and activity_camera_lookat_pos (three
	// numbers with character 31 between them). Without them it is 0, 0, 0, and the client then puts its camera behind
	// and above the cannon itself.
	void LoadConfigData() override;
	void Serialize(RakNet::BitStream& outBitStream, bool isInitialUpdate) override;

	/**
	 * Returns the static params for the shooting gallery
	 * @return the static params for the shooting gallery
	 */
	const StaticShootingGalleryParams& GetStaticParams() const { return m_StaticParams; };

	/**
	 * Sets the static parameters for the shooting gallery, see `StaticShootingGalleryParams`
	 * @param params the params to set
	 */
	void SetStaticParams(const StaticShootingGalleryParams& params);

	/**
	 * Returns the dynamic params for the shooting gallery
	 * @return the dynamic params for the shooting gallery
	 */
	const DynamicShootingGalleryParams& GetDynamicParams() const { return m_DynamicParams; };

	/**
	 * Sets the mutable params for the shooting gallery, see `DynamicShootingGalleryParams`
	 * @param params the params to set
	 */
	void SetDynamicParams(const DynamicShootingGalleryParams& params);

	/**
	 * Sets the entity that's currently playing the shooting gallery
	 * @param playerID the entity to set
	 */
	/**
	 * The player's aim, from their UpdateShootingGalleryRotation: the cannon's angle, facing and muzzle position, sent
	 * to the clients (live serialized the cannon with each one; a client not in the cannon turns it to match).
	 */
	void SetAim(float angle, const NiPoint3& facing, const NiPoint3& muzzlePosition);

	// The player in the cannon, also one of the activity's players (live serialized them with their values)
	void SetCurrentPlayerID(LWOOBJID playerID);

	/**
	 * Returns the player that's currently playing the shooting gallery
	 * @return the player that's currently playing the shooting gallery
	 */
	LWOOBJID GetCurrentPlayerID() const { return m_CurrentPlayerID; };

	// The player leaving the cannon: no longer its user or one of its activity players (live, after ActivityExit)
	void RemoveCurrentPlayer();

	// What a client sends for the cannon: only for the player in it. Its aim, and a shot (the cannon's script hears of
	// it as OnShootingGalleryFire).
	bool MsgUpdateShootingGalleryRotation(GameMessages::NetGameMsgEvent<GameMessages::UpdateShootingGalleryRotation>& event);
	bool MsgShootingGalleryFire(GameMessages::NetGameMsgEvent<GameMessages::ShootingGalleryFire>& event);
	// The cannon's settings from its script (SetShootingGalleryParams), sent to the clients
	bool MsgSetShootingGalleryParams(GameMessages::SetShootingGalleryParams& msg);
	// Where the script puts the player, relative to the cannon, and whether its scores go to the leaderboard
	const NiPoint3& GetPlayerPosOffset() const { return m_PlayerPosOffset; }
	bool GetUseLeaderboards() const { return m_UseLeaderboards; }

	// The shot at a point: it leaves the muzzle (the object plus the muzzle offset, turned to the aim) at the
	// cannon's velocity, on the low or the high arc
	bool MsgCalculateFiringParameters(GameMessages::CalculateFiringParameters& msg);
	// The velocity that takes a shot from start to target at the given speed under the given gravity (pulling down);
	// nullopt when the target is out of reach
	static std::optional<NiPoint3> BallisticVelocity(const NiPoint3& start, const NiPoint3& target, float speed, float gravity, bool highArc);

	// The gallery's own boxes (start and stop, shown by its client component) answered by the player in the cannon
	bool MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event);

	// The cannon's user the clients get while a player is in it, as live; the server keeps the real player in
	// m_CurrentPlayerID
	// The gravity for a shot when the zone has none
	static constexpr float DEFAULT_GRAVITY = 9.8f;

	static constexpr LWOOBJID SERIALIZED_USER_IN_USE = 0x1fedc00000000001;
private:

	/**
	 * The player that's currently playing the shooting gallery
	 */
	LWOOBJID m_CurrentPlayerID = LWOOBJID_EMPTY;

	/**
	 * The static parameters for the shooting gallery, see `StaticShootingGalleryParams`
	 */
	StaticShootingGalleryParams m_StaticParams{};

	/**
	 * The dynamic params for the shooting gallery, see `DynamicShootingGalleryParams`
	 */
	DynamicShootingGalleryParams m_DynamicParams{};

	NiPoint3 m_PlayerPosOffset{};
	bool m_UseLeaderboards = true;

	/**
	 * Whether or not the component should be serialized
	 */
	bool m_Dirty = false;
};
