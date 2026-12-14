#ifndef SWITCHCOMPONENT_H
#define SWITCHCOMPONENT_H

#include "RakNetTypes.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "QuickBuildComponent.h"
#include "BouncerComponent.h"
#include <algorithm>
#include <functional>
#include <set>
#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct CollisionPhantom;
	struct OffCollisionPhantom;
}

/**
 * A component for switches in game, including pet triggered switches.
 */
class SwitchComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SWITCH;

	SwitchComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;
	~SwitchComponent() override;

	// The client's Startup: the switch hears of the volume it is pressed in
	void Startup() override;

	void Run(float deltaTime) override;
	bool OnRequestUse(GameMessages::RequestUseEvent& event);
	// A user stepped into or out of the switch's volume
	bool MsgCollisionPhantom(GameMessages::CollisionPhantom& msg);
	bool MsgOffCollisionPhantom(GameMessages::OffCollisionPhantom& msg);

	// Enters the switch if entity has one of the factions it responds to (a use or a touch); a pet bouncer's switch is
	// only pressed by a pet jumping on it (PetJumped)
	void EnterIfResponding(Entity* entity);

	/**
	 * A pet (of a faction the switch responds to) jumped on this pet bouncer's switch. The switch plays its effect and
	 * animation and is pressed (live never sent it pressed: the clients are not told); once the pet lands, after
	 * landingTime, the bouncer bounces and the switch lets go, in one server tick. Each jump gets its own bounce.
	 * @param pet the pet
	 * @param landingTime seconds until the pet lands: the length of its jump animation
	 */
	void PetJumped(Entity* pet, float landingTime);

	Entity* GetParentEntity() const;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Sets whether the switch is on or off.
	 * @param active whether the switch is on or off.
	 */
	void SetActive(bool active);

	/**
	 * Returns whether the switch is on or off.
	 */
	bool GetActive() const;

	/**
	 * Sets the attached pet bouncer
	 * @param value the attached pet bouncer
	 */
	void SetPetBouncer(BouncerComponent* value);

	/**
	 * Returns the attached pet bouncer
	 */
	BouncerComponent* GetPetBouncer() const;

	/**
	 * Invoked when a entity enters the trigger area.
	 */
	void EntityEnter(Entity* entity);

	/**
	 * Invoked when a entity leaves the trigger area.
	 */
	void EntityLeave(Entity* entity);

	/**
	 * Returns the closest switch from a given position
	 * @param position the position to check
	 * @return the closest switch from a given position
	 */
	static SwitchComponent* GetClosestSwitch(NiPoint3 position);

	/**
	 * Calls back when the switch is activated (true) and when it is deactivated (false): what an object's script asks
	 * a switch for with a notification request for ObjectActivated and ObjectDeactivated
	 */
	void AddActivationCallback(const std::function<void(bool)>& callback) { m_ActivationCallbacks.push_back(callback); }

	/**
	 * Whether the switch is held down by the users standing on it (a pressure switch that does not deactivate with a
	 * timer) rather than reset by its timer
	 */
	bool IsHeldByPressure() const { return m_IsPressureSwitch && !m_IsTimedSwitch; }

	const std::vector<int32_t>& GetFactionsToRespondTo() const {
		return m_FactionsToRespondTo;
	}

private:
	/**
	 * A list of all pet switches.
	 */
	static std::vector<SwitchComponent*> petSwitches;

	/**
	 * Attached rebuild component.
	 */
	QuickBuildComponent* m_QuickBuild;

	/**
	 * If the switch is on or off.
	 */
	bool m_Active;

	/**
	 * The amount of entities in the trigger area.
	 */
	int m_EntitiesOnSwitch = 0;

	/**
	 * The switch reset time
	 */
	int m_ResetTime = INT_MAX;

	/**
	 * Timer for resetting the switch
	 */
	float m_Timer = 0.0f;

	/**
	 * Attached pet bouncer
	 */
	BouncerComponent* m_PetBouncer = nullptr;

	/**
	 * Turns the switch on: the activated trigger event, the activation callbacks and the switch's group. A switch that
	 * is quick built is only turned on once built.
	 * @return whether it was turned on
	 */
	bool Activate(Entity* entity);

	/**
	 * Turns the switch off: the deactivated trigger event, the activation callbacks and the switch's group
	 * @param deactivator who let it go (the user stepping off); the switch itself when its timer or a bounce did
	 */
	void Deactivate(Entity* deactivator = nullptr);

	// Whether entity has one of the factions the switch responds to
	bool RespondsTo(const Entity* entity) const;

	// The pet landed: the bouncer bounces, the switch lets go and the pet can jump again
	void ReleasePetBounce(LWOOBJID petID);

	// A pet's jump on a pet bouncer's switch, until it lands
	struct PendingPetBounce {
		LWOOBJID pet = LWOOBJID_EMPTY;
		float timeLeft = 0.0f;
	};
	std::vector<PendingPetBounce> m_PendingPetBounces;

	/**
	 * The level config's is_pressure_switch and is_timed_switch
	 */
	bool m_IsPressureSwitch = false;
	bool m_IsTimedSwitch = false;

	/**
	 * The level config's switch_users_required: how many users a pressure switch needs standing on it
	 */
	uint32_t m_UsersRequired = 1;

	/**
	 * The users (of a faction the switch responds to) standing on a pressure switch
	 */
	std::set<LWOOBJID> m_UsersOnSwitch;

	std::vector<int32_t> m_FactionsToRespondTo{};

	std::vector<std::function<void(bool)>> m_ActivationCallbacks;
};

#endif // SWITCHCOMPONENT_H
