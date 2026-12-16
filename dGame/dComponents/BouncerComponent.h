#ifndef BOUNCERCOMPONENT_H
#define BOUNCERCOMPONENT_H

#include "dCommonVars.h"
#include "RakNetTypes.h"
#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct CollisionPhantom;
	struct OffCollisionPhantom;
	struct GetObjectReportInfo;
}

/**
 * Attached to bouncer entities, allowing other entities to bounce off of it
 */
class BouncerComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::BOUNCER;

	BouncerComponent(Entity* parentEntity, const int32_t componentID);

	void LoadConfigData() override;
	// The client's Startup: the bouncer hears of the players in its volume
	void Startup() override;
	~BouncerComponent() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	Entity* GetParentEntity() const;

	// Where the bouncer sends a player (bouncer_destination), zero when it has none
	const NiPoint3& GetDestination() const { return m_Destination; }

	/**
	 * Sets whether or not this bouncer needs to be activated by a pet
	 * @param value whether or not this bouncer needs to be activated by a pet
	 */
	void SetPetEnabled(bool value);

	/**
	 * Turns the pet bouncer on or off on the clients (BouncerActiveStatus); a client bounces a player that touches an
	 * active bouncer
	 * @param value whether or not this bouncer is activated by a pet
	 */
	void SetPetBouncerEnabled(bool value);

	/**
	 * The pet bouncer's bounce once the pet that jumped on its switch lands, all in one server tick as live: the bouncer
	 * turns on, each player in its volume is asked to bounce (RequestClientBounce), it plays its bounce effect and
	 * turns off again.
	 */
	void PetBounce();

	// A player entered or left the bouncer's volume
	void PlayerEnter(const Entity* player);
	void PlayerLeave(const Entity* player);
	// Something entered or left the volume (only a player is kept)
	bool MsgCollisionPhantom(GameMessages::CollisionPhantom& msg);
	bool MsgOffCollisionPhantom(GameMessages::OffCollisionPhantom& msg);

	// The players in the bouncer's volume, in the order they entered
	const std::vector<LWOOBJID>& GetPlayersInVolume() const { return m_PlayersInVolume; }

	/**
	 * Gets whether this bouncer should be enabled using pets
	 * @return whether this bouncer should be enabled using pets
	 */
	bool GetPetEnabled() const;

	/**
	 * Gets whether this bouncer is currently activated by a pet
	 * @return whether this bouncer is currently activated by a pet
	 */
	bool GetPetBouncerEnabled() const;

	/**
	 * Finds the switch used to activate this bouncer if its pet-enabled and stores this components' state there
	 */
	void LookupPetSwitch();

	bool MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

private:
	/**
	 * Whether this bouncer needs to be activated by a pet
	 */
	bool m_PetEnabled;

	/**
	 * Whether this bouncer is currently being activated by a pet
	 */
	bool m_PetBouncerEnabled;

	/**
	 * Whether the pet switch for this bouncer has been located
	 */
	bool m_PetSwitchLoaded;

	// The bouncer destination
	NiPoint3 m_Destination;

	// The speed at which the player is bounced
	float m_Speed{};

	// Whether to use a high arc for the bounce trajectory
	bool m_UsesHighArc{};

	// Lock controls when bouncing
	bool m_LockControls{};
	
	// Ignore collision when bouncing
	bool m_IgnoreCollision{};

	// Stick the landing afterwards or let the player slide
	bool m_StickLanding{};
	
	// Whether or not there is a group name
	bool m_UsesGroupName{};

	// The group name for targets
	std::string m_GroupName{};

	// The number of targets to activate the bouncer
	int32_t m_MinNumTargets{};

	// The cinematic path to play during the bounce
	std::string m_CinematicPath{};

	// The players in the bouncer's volume
	std::vector<LWOOBJID> m_PlayersInVolume;
};

#endif // BOUNCERCOMPONENT_H
