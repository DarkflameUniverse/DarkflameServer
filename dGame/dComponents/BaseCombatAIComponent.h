#ifndef BASECOMBATAICOMPONENT_H
#define BASECOMBATAICOMPONENT_H

#include "RakNetTypes.h"
#include "dCommonVars.h"
#include "NiPoint3.h"
#include "Behavior.h"
#include "dpWorld.h"
#include "dpEntity.h"
#include "Component.h"
#include "eReplicaComponentType.h"
#include "dpCollisionFilter.h"

#include <optional>
#include <vector>
#include <map>

struct ObjectLoadState;

namespace GameMessages {
	struct SetTetherPoint;
	struct EnableCombatAIComponent;
	struct ClearThreatList;
	struct AddThreatRating;
	struct GetObjectReportInfo;
	struct CollisionPhantom;
	struct OffCollisionPhantom;
};

class MovementAIComponent;
class Entity;

/**
 * The current state of the AI
 */
enum class AiState : uint32_t {
	idle = 0,   // Doing nothing
	aggro,      // Waiting for an enemy to cross / running back to spawn
	tether,     // Chasing an enemy
	spawn,      // Spawning into the world
	dead        // Killed
};

/**
 * Represents a skill that can be cast by this enemy, including its cooldowns, which determines how often the skill
 * may be cast.
 */
struct AiSkillEntry
{
	uint32_t skillId{};

	float cooldown{};

	float abilityCooldown{};

	Behavior* behavior{};

	int32_t combatWeight{};
};

/**
 * Handles the AI of entities, making them wander, tether and attack their enemies
 */
class BaseCombatAIComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::BASE_COMBAT_AI;

	// The collision groups of players and enemies in PhysicsComponent
	static constexpr uint32_t PLAYER_COLLISION_GROUP = 10;
	static constexpr uint32_t ENEMY_COLLISION_GROUP = 12;

	// The aggro sensor's filter: it sees the bodies of players and enemies, targets are then picked by faction.
	// Seeing only players left AI that fights enemies (the AG Sentinel camp guards, faction 55 against the
	// stromlings) with nothing to target.
	static constexpr uint32_t AGGRO_SENSOR_FILTER = dpCollisionFilter::GROUP_MASK
		| (1u << (PLAYER_COLLISION_GROUP - 1)) | (1u << (ENEMY_COLLISION_GROUP - 1));

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	BaseCombatAIComponent(Entity* parentEntity, int32_t componentID);

	void LoadDataFromTemplate() override;
	void LoadConfigData() override;

	// The tether speed a BaseCombatAIComponent row gives (4 without one), before the component exists
	static float TetherSpeedOf(int32_t componentID);

	// The client's values for what no BaseCombatAIComponent row (or an empty column) sets
	static constexpr float DEFAULT_HARD_TETHER_RADIUS = 50.0f;
	static constexpr float DEFAULT_SOFT_TETHER_RADIUS = 25.0f;
	static constexpr float DEFAULT_AGGRO_RADIUS = 30.0f;
	static constexpr float DEFAULT_PURSUIT_SPEED = 15.0f;
	static constexpr float DEFAULT_TETHER_SPEED = 15.0f;

	// The aggro and tether radii, resolved as the client's LWOBaseCombatAiComponent does
	struct Radii {
		float aggro{};
		float hardTether{};
		float softTether{};
	};

	// The BaseCombatAIComponent row's radii over the current ones: negative values are ignored, the soft tether
	// defaults to the hard one, and neither tether is smaller than the aggro radius; a missing (NULL) aggro radius is 0
	static Radii ResolveTemplateRadii(Radii current, std::optional<float> aggro, std::optional<float> hardTether, std::optional<float> softTether);

	// The level config's radii: tetherRadius sets both tethers, softtetherRadius the soft one, aggroRadius the aggro one
	static Radii ResolveConfigRadii(Radii current, std::optional<float> tether, std::optional<float> softTether, std::optional<float> aggro);
	~BaseCombatAIComponent() override;

	void Run(float deltaTime) override;
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Get the current behavioral state of the enemy
	 * @return the current state
	 */
	AiState GetState() const { return m_State; }

	/**
	 * Set the current behavioral state of the enemy
	 * @param state the state to change to
	 */
	void SetState(AiState state) { m_State = state; }

	/**
	 * Writes the state and target block in the next update even though neither changed
	 */
	void RewriteStateAndTarget() { m_DirtyStateOrTarget = true; }

	/**
	 * Checks if the target may be an enemy of this entity
	 * @param target the target to check for
	 * @return whether the target is a valid enemy for this entity or not
	 */
	bool IsEnemy(LWOOBJID target) const;

	/**
	 * Gets the current target ID that this entity will attack
	 * @return the current target ID of this entity
	 */
	LWOOBJID GetTarget() const { return m_Target; }

	/**
	 * Sets the target that this entity will attack
	 * @param target the target to set
	 */
	void SetTarget(LWOOBJID target);

	/**
	 * Gets the current target entity that this entity will attack
	 * @return the current target entity of this entity
	 */
	Entity* GetTargetEntity() const;

	/**
	 * Taunts this entity, making it a higher or lower threat for this entity. Increasing or decreasing the chance to
	 * be attacked.
	 * @param offender the entity that triggered the taunt
	 * @param threat how high to increase the threat for the offender
	 */
	void Taunt(LWOOBJID offender, float threat);

	/**
	 * Gets the current threat level for an offending entity
	 * @param offender the entity to get the threat for
	 * @return the current threat level of the offending entity, 0 if the entity is not a threat
	 */
	float GetThreat(LWOOBJID offender);

	/**
	 * Sets the threat level for an entity
	 * @param offender the entity to set the threat level for
	 * @param threat the threat level to set
	 */
	void SetThreat(LWOOBJID offender, float threat);

	// Every combat AI in the world forgets its threat from offender (RemoveFromAllThreatLists)
	static void RemoveFromAllThreatLists(LWOOBJID offender);

	/**
	 * Gets the position where the entity spawned
	 * @return the position where the entity spawned
	 */
	const NiPoint3& GetStartPosition() const;

	/**
	 * Removes all threats for this entities, and thus chances for it attacking other entities
	 */
	void ClearThreat();

	/**
	 * Makes the entity continue to wander to a random point around it's starting position
	 */
	void Wander();

	/**
	 * Continues a step in the aggro state, making sure that the entity is around its start position, if an entity
	 * crosses its aggro range this will set the state to tether.
	 */
	void OnAggro();

	/**
	 * Continues a step in the tether state, making the entity run towards its target, if the target is outside of its
	 * tether range, this will change the state to aggro
	 */
	void OnTether();

	/**
	 * Gets whether or not the entity is currently stunned
	 * @return whether the entity is currently stunned
	 */
	bool GetStunned() const;

	/**
	 * (un)stuns the entity, determining whether it'll be able to attack other entities
	 * @param value whether the enemy is stunned
	 */
	void SetStunned(bool value);

	/**
	 * Gets if this entity may be stunned
	 * @return if this entity may be stunned
	 */
	bool GetStunImmune() const;

	/**
	 * Set the stun immune value, determining if the entity may be stunned
	 * @param value
	 */
	void SetStunImmune(bool value);

	/**
	 * Gets the current speed at which an entity runs when tethering
	 * @return the current speed at which an entity runs when tethering
	 */
	float GetTetherSpeed() const;

	/**
	 * Sets the speed at which an entity will tether
	 * @param value the new tether speed
	 */
	void SetTetherSpeed(float value);

	/**
	 * Stuns the entity for a certain amount of time, will not work if the entity is stun immune
	 * @param time the time to stun the entity, if stunnable
	 * @param force whether or not to force the stun and ignore checks
	 */
	void Stun(float time, const bool force = false);

	/**
	 * Gets the radius that will cause this entity to get aggro'd, causing a target chase
	 * @return the aggro radius of the entity
	 */
	float GetAggroRadius() const;

	/**
	 * Sets the aggro radius, causing the entity to start chasing enemies in this range
	 * @param value the aggro radius to set
	 */
	void SetAggroRadius(float value);

	// The combat settings a script overrides (the Lua AI's Set table): tetherRadius is how far it chases from
	// home, AggroDist how far from its target it stops to attack, and the pursuit speed the multiple of its base
	// speed it chases at
	void SetHardTetherRadius(const float value) { m_HardTetherRadius = value; }
	float GetHardTetherRadius() const { return m_HardTetherRadius; }
	float GetSoftTetherRadius() const { return m_SoftTetherRadius; }
	void SetAttackRadius(const float value) { m_AttackRadius = value; }
	float GetAttackRadius() const { return m_AttackRadius; }
	void SetPursuitSpeed(const float value) { m_PursuitSpeed = value; }
	float GetPursuitSpeed() const { return m_PursuitSpeed; }

	/**
	 * Makes the entity look at a certain point in space
	 * @param point the point to look at
	 */
	void LookAt(const NiPoint3& point);

	/**
	 * (dis)ables the AI, causing it to stop/start attacking enemies
	 * @param value
	 */
	void SetDisabled(bool value);

	/**
	 * Gets the current state of the AI, whether or not it's looking for enemies to attack
	 * @return
	 */
	bool GetDistabled() const;

	/**
	 * Turns the entity asleep, stopping updates to its physics volumes
	 */
	void Sleep();

	/**
	 * Wakes the entity, allowing updates to its physics volumes
	 */
	void Wake();

	// Force this entity to tether and ignore all other actions
	void ForceTether();

	// heals the entity to full health and armor
	// and tethers them to their spawn point
	void TetherLogic();

	// Ignore a threat for a certain amount of time
	void IgnoreThreat(const LWOOBJID target, const float time);

	bool MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// The client's Startup: the fighter hears of what enters and leaves its volume
	void Startup() override;
	bool MsgCollisionPhantom(GameMessages::CollisionPhantom& msg);
	bool MsgOffCollisionPhantom(GameMessages::OffCollisionPhantom& msg);

	// The enemies in the object's phantom volume (those that have left the world are forgotten)
	std::vector<LWOOBJID> GetTargetsInPhantom();

	void SetStartingPosition(const NiPoint3& pos) { m_StartPosition = pos; }

	// A script's SetTetherPoint: the AI's leash point becomes tetherPt; a radius above 0 becomes its hard tether
	// radius, 0 keeps the radius it has
	bool MsgSetTetherPoint(GameMessages::SetTetherPoint& msg);
	// A script switches the AI on or off
	bool MsgEnableCombatAIComponent(GameMessages::EnableCombatAIComponent& msg);
	bool MsgClearThreatList(GameMessages::ClearThreatList& msg);
	bool MsgAddThreatRating(GameMessages::AddThreatRating& msg);

	bool GetOutOfCombat() const { return m_OutOfCombat; }

	bool GetIsTethering() const { return m_TetherEffectActive; }

private:
	/**
	 * Returns the current target or the target that currently is the largest threat to this entity
	 * @return the current highest priority enemy of this entity
	 */
	LWOOBJID FindTarget();

	/**
	 * Handles anything attack related for the game loop, e.g.: finding targets, sticking with targets and attacking
	 * them, depending on cooldowns.
	 * @param deltaTime the time since the last game tick
	 */
	void CalculateCombat(float deltaTime);

	/**
	 * Gets all the targets that are in the aggro collision phantom of this entity
	 * @return the targets within the aggro range of this entity
	 */
	std::vector<LWOOBJID> GetTargetWithinAggroRange();

	/**
	 * @brief Sets the AiState and prepares the entity for serialization next frame.
	 *
	 */
	void SetAiState(AiState newState);

	/**
	 * The current state of the AI
	 */
	AiState m_State;

	/**
	 * The target this entity is currently trying to attack
	 */
	LWOOBJID m_Target;

	/**
	 * The aggro physics volumes of this entity
	 */
	dpEntity* m_dpEntity{ nullptr };
	dpEntity* m_dpEntityEnemy{ nullptr };

	/**
	 * The max radius of this entity to an enemy allowing it to be chased
	 */
	float m_HardTetherRadius = DEFAULT_HARD_TETHER_RADIUS;

	/**
	 * A soft radius for the tether, currently unused
	 */
	float m_SoftTetherRadius = DEFAULT_SOFT_TETHER_RADIUS;

	/**
	 * The speed at which this entity chases enemies
	 */
	float m_PursuitSpeed = DEFAULT_PURSUIT_SPEED;

	/**
	 * The radius that can cause enemies to aggro this entity
	 */
	float m_AggroRadius = DEFAULT_AGGRO_RADIUS;

	/**
	 * The speed at which an enemy wanders around
	 */
	float m_TetherSpeed = DEFAULT_TETHER_SPEED;

	/**
	 * How close this entity needs to be to an enemy to allow attacks
	 */
	float m_AttackRadius = 5.0f;

	/**
	 * Timer before we start attacking others
	 */
	float m_Timer = 0.0f;

	/**
	 * Timer to serializing this entity
	 */
	float m_SoftTimer = 0.0f;

	/**
	 * The skills this entity can cast on enemies
	 */
	std::vector<AiSkillEntry> m_SkillEntries;

	/**
	 * The current enemies and their respective threats to this entity
	 */
	std::map<LWOOBJID, float> m_ThreatEntries;

	/**
	 * The component that handles movement AI, also owned by this entity
	 */
	MovementAIComponent* m_MovementAI;

	/**
	 * The position at which this entity spawned
	 */
	NiPoint3 m_StartPosition;

	/**
	 * For how long this entity has been stunned
	 */
	float m_StunTime = 0;

	/**
	 * If this entity is stunned
	 */
	bool m_Stunned = false;

	/**
	 * If this entity is immune to stunds
	 */
	bool m_StunImmune = false;

	/**
	 * How long this entity needs to execute its skill
	 */
	float m_SkillTime = 0;

	/**
	 * If the entity is currently showing the exclamation mark icon above its head
	 */
	bool m_TetherEffectActive = false;

	/**
	 * How long the tether effect will remain active
	 */
	float m_TetherTime = 0;

	/**
	 * How long until we will consider this entity out of combat, resetting its health and armor
	 */
	float m_OutOfCombatTime = 0;

	/**
	 * If the entity is currently out of combat, resetting its health and armor if it just came out of combat
	 */
	bool m_OutOfCombat = false;

	/**
	 * If the AI is currently disabled
	 */
	bool m_Disabled = false;

	/**
	 * If the threat list should be updated
	 */
	bool m_DirtyThreat = false;

	/**
	 * Whether or not the Component has dirty information and should update next frame
	 *
	 */
	bool m_DirtyStateOrTarget = false;

	// Min amount of time to remain as in combat after casting a skill
	float m_MinRoundLength = 0.0f;
	
	// max amount of time to remain as in combat after casting a skill
	float m_MaxRoundLength = 0.0f;

	// The amount of time the entity will be forced to tether for
	float m_ForcedTetherTime = 0.0f;

	float m_CombatRoundLength = 0.0f;

	// The amount of time a removed threat will be ignored for. 
	std::map<LWOOBJID, float> m_RemovedThreatList;

	// What is in the object's phantom volume, in the order it entered
	std::vector<LWOOBJID> m_TargetsInPhantom;

	/**
	 * Whether the current entity is a mech enemy, needed as mechs tether radius works differently
	 * @return whether this entity is a mech
	 */
	bool IsMech();
};

#endif // BASECOMBATAICOMPONENT_H
