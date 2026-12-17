/*
 * Darkflame Universe
 * Copyright 2024
 */

#ifndef SKILLCOMPONENT_H
#define SKILLCOMPONENT_H

#include <map>
#include <set>

#include "BehaviorContext.h"
#include "BitStream.h"
#include "Component.h"
#include "Entity.h"
#include "Logger.h"
#include "eReplicaComponentType.h"
#include "BehaviorSlot.h"

#include <array>

struct ObjectLoadState;

namespace GameMessages {
	struct StartSkill;
	struct SyncSkill;
	struct RequestServerProjectileImpact;
	struct CasterDead;
	struct GetSkills;
	struct GetSkillInfo;
	struct SelectSkill;
	struct PlayEmote;
}

struct ProjectileSyncEntry {
	LWOOBJID id = LWOOBJID_EMPTY;

	bool calculation = false;

	mutable float time = 0;

	float maxTime = 0;

	NiPoint3 startPosition{};

	NiPoint3 lastPosition{};

	NiPoint3 velocity{};

	bool trackTarget = false;

	float trackRadius = 0;

	BehaviorContext* context = nullptr;

	LOT lot = LOT_NULL;

	BehaviorBranchContext branchContext{ 0, 0 };

	int32_t skillId{ 0 };

	explicit ProjectileSyncEntry();
};

struct SkillExecutionResult {
	bool success;

	float skillTime;
};

/**
 * The SkillComponent of an entity. This manages both player and AI skills, such as attacks and consumables.
 * There are two sets of skill methods: one for player skills and one for server-side calculations.
 *
 * Skills are a built up by a tree of behaviors. See dGame/dBehaviors/ for a list of behaviors.
 *
 * This system is very convoluted and still has a lot of unknowns.
 */
class SkillComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SKILL;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	explicit SkillComponent(Entity* parent, const int32_t componentID);
	~SkillComponent() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	// Messages a client sends about the skills of its player (or its vehicle); a client's is only acted on for those.
	// A cast starts the skill (and is echoed to every other client), a sync feeds it more behavior data, a projectile
	// impact syncs a player's projectile, and a caster that is dead ends its running skill.
	bool MsgStartSkill(GameMessages::NetGameMsgEvent<GameMessages::StartSkill>& event);
	bool MsgSyncSkill(GameMessages::NetGameMsgEvent<GameMessages::SyncSkill>& event);
	bool MsgRequestServerProjectileImpact(GameMessages::NetGameMsgEvent<GameMessages::RequestServerProjectileImpact>& event);
	bool MsgCasterDead(GameMessages::NetGameMsgEvent<GameMessages::CasterDead>& event);
	// A script's GetSkills: GetClientSkills, ascending by skill ID
	bool MsgGetSkills(GameMessages::GetSkills& msg);
	// A script's GetSkillInfo: the skill's SkillBehavior row
	bool MsgGetSkillInfo(GameMessages::GetSkillInfo& msg);

	// The player picked a skill (only used to fix invisible inventory items on first load), or plays an emote
	// (shown to everyone, and counted for missions and the scripts near it). Both only for the player that sent them.
	bool MsgSelectSkill(GameMessages::NetGameMsgEvent<GameMessages::SelectSkill>& event);
	bool MsgPlayEmote(GameMessages::NetGameMsgEvent<GameMessages::PlayEmote>& event);

	/**
	 * Computes skill updates. Invokes CalculateUpdate.
	 */
	void Run(float deltaTime) override;

	/**
	 * Loads the cooldown groups still running at the last save: <skil sc="group:seconds;group:seconds;"/>
	 */
	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;

	/**
	 * Saves the running cooldown groups the way live did and the client reads them (LWOSkillComponent::LoadFromSaveData
	 * splits sc on ';' and ':' into a cooldown group and the seconds left)
	 */
	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	/**
	 * Starts the cooldown of a skill's cooldown group (SkillBehavior.cooldowngroup, cooldown) when the player casts it
	 */
	void StartCooldown(uint32_t skillID);

	/**
	 * The cooldown groups running and the seconds left on each
	 */
	const std::map<int32_t, float>& GetCooldownGroups() const { return m_CooldownGroups; }

	/**
	 * Computes server-side skill updates.
	 */
	void CalculateUpdate(float deltaTime);

	/**
	 * Resets all skills, projectiles, and other calculations.
	 */
	void Reset();

	// The object leaves the world: its skills in flight end before its last update (the client clears them in Shutdown)
	void Preshutdown() override { Reset(); }

	/**
	 * Interrupts active skills.
	 */
	void Interrupt();

	/**
	 * As the client does on CancelSkillCast: every running duration ends now, undoing its action (a speed, a buff),
	 * and the skills keep their other timers
	 */
	void CancelSkillCast();

	/**
	 * Ends a skill this entity is running: drops its behaviors (and their pending hits and projectiles) with that
	 * skill handle
	 * @param skillUid the skill handle
	 */
	void EndSkill(uint32_t skillUid);

	/**
	 * @return whether this entity runs a skill with that handle
	 */
	bool HasSkill(uint32_t skillUid) const { return m_managedBehaviors.contains(skillUid); }

	/**
	 * @return whether a skill with that handle still waits for the client to sync one of its behaviors
	 */
	bool IsSkillPending(uint32_t skillUid) const;

	/**
	 * The skills a client may start for this object: the skills of its own LOT (ObjectSkills: a player's default
	 * skill, a car's or a shooting gallery cannon's skills, an enemy's combat skills), and the skills its equipped items
	 * gave it (InventoryComponent::GetSkills, what the client was told with AddSkill; a GM's /setskillslot too).
	 */
	std::set<uint32_t> GetClientSkills() const;

	/**
	 * Whether a client may start skillID for this object: one of GetClientSkills, or the use skill (ObjectSkills cast
	 * type 3 or 4) of the item the cast names when that item is the caster's (or was consumed just now)
	 */
	bool IsClientSkill(uint32_t skillID, LWOOBJID itemID = LWOOBJID_EMPTY) const;

	/**
	 * Gives this object a temporary skill: one it may cast iTimesCanCast times, or for timeSecs seconds (a race car's
	 * weapon from a pickup), and tells the client (AddSkill to sysAddr) in slot 0, which makes it the object's active
	 * skill there. As the client's skill component keeps them: a skill it already has keeps the larger count and time;
	 * a new one replaces the other temporary skill it had (one at a time). castType goes with it in the AddSkill: a race
	 * car fires only a skill of the weapon cast type (6), which the client looks up among the car's skills.
	 */
	void AddTemporarySkill(uint32_t skillID, int32_t timesCanCast, float timeSecs, const SystemAddress& sysAddr, int32_t castType = 0);

	/**
	 * A cast of a temporary skill uses one of its casts; the last one takes the skill away (the client removes it
	 * itself). Nothing for a skill that is not temporary or has no count.
	 */
	void UseTemporarySkill(uint32_t skillID);

	// How many casts a temporary skill has left: -1 when it has none or no count
	int32_t GetTimesCanCast(uint32_t skillID) const;

	// Whether the object has this temporary skill
	bool HasTemporarySkill(uint32_t skillID) const { return m_TemporarySkills.contains(skillID); }

	/**
	 * Lets the client start skillID once, at one of targets (StartSkill's optionalTargetID): a skill a client script
	 * adds and casts itself (its AddSkill stays on the client, so the server never hears of it), allowed by the
	 * server's handling of the use that makes the script cast it. The client is told nothing. A new allowance of the
	 * skill replaces the one it had.
	 */
	void AllowScriptCast(uint32_t skillID, std::set<LWOOBJID> targets);

	// Whether the client may start skillID at target once (AllowScriptCast)
	bool IsScriptCastAllowed(uint32_t skillID, LWOOBJID target) const;

	// Whether a client's start with this skill handle was not cast (its skill was not IsClientSkill); its syncs are
	// dropped too
	bool IsSkippedClientHandle(uint32_t skillUid) const { return m_SkippedClientHandles.contains(skillUid); }

	// The action bar slot of each of a skill set's slots, slot1 to slot4 (LWOSkillComponent::msgUseSkillSet)
	static constexpr std::array<BehaviorSlot, 4> SKILL_SET_SLOTS = { BehaviorSlot::Primary, BehaviorSlot::Head, BehaviorSlot::Offhand, BehaviorSlot::Neck };

	/**
	 * A player's skill set (SkillSets) from the object they possess, as the client's skill component keeps it: the
	 * player's client is told (UseSkillSet), and once it has taken the possession (AcknowledgePossession) the
	 * possessed object gets the set's skills (AddSkill, from the skill set, in the set's slots), which its client casts
	 * them from and shows on the action bar. A set already in use is replaced.
	 */
	void UseSkillSet(int32_t setId, LWOOBJID possessedId);
	// The skill set leaves: the possessed object's skills from it go, and the client is told (UseSkillSet, remove)
	void RemoveSkillSet(int32_t setId, LWOOBJID possessedId);
	// The player's client has taken the possession of possessedId: the skill set's skills go to it
	void OnPossessionAcknowledged(LWOOBJID possessedId);
	int32_t GetSkillSetID() const { return m_SkillSet.setId; }
	LWOOBJID GetSkillSetPossessedID() const { return m_SkillSet.possessedId; }

	// A skill a skill set gives this (possessed) object: its possessor's client hears of it (AddSkill, not
	// temporary) and may start it for this object; RevokeSkillSetSkill takes one reference of it away (RemoveSkill)
	void GrantSkillSetSkill(uint32_t skillID, BehaviorSlot slot, const SystemAddress& possessor);
	void RevokeSkillSetSkill(uint32_t skillID, const SystemAddress& possessor);
	bool HasSkillSetSkill(uint32_t skillID) const { return m_SkillSetSkills.contains(skillID); }
	// Its possessor left: the skill set skills it still had are gone (its client drops them with the possession)
	void ForgetSkillSetSkills() { m_SkillSetSkills.clear(); }

	/**
	 * Starts a player skill. Should only be called when the server receives a start skill message from the client.
	 * @param behaviorId the root behavior ID of the skill
	 * @param skillUid the unique ID of the skill given by the client
	 * @param bitStream the bitSteam given by the client to determine the behavior path
	 * @param target the explicit target of the skill
	 * @param castType the StartSkill cast type
	 */
	bool CastPlayerSkill(uint32_t behaviorId, uint32_t skillUid, RakNet::BitStream& bitStream, LWOOBJID target, uint32_t skillID = 0, int32_t castType = 0);

	/**
	 * Continues a player skill. Should only be called when the server receives a sync message from the client.
	 * @param skillUid the unique ID of the skill given by the client
	 * @param syncId the unique sync ID of the skill given by the client
	 * @param bitStream the bitSteam given by the client to determine the behavior path
	 */
	void SyncPlayerSkill(uint32_t skillUid, uint32_t syncId, RakNet::BitStream& bitStream);

	/**
	 * Continues a player projectile calculation. Should only be called when the server receives a projectile sync message from the client.
	 * @param projectileId the unique ID of the projectile given by the client
	 * @param bitStream the bitSteam given by the client to determine the behavior path
	 * @param target the explicit target of the target
	 */
	void SyncPlayerProjectile(LWOOBJID projectileId, RakNet::BitStream& bitStream, LWOOBJID target);

	/**
	 * Registers a player projectile. Should only be called when the server is computing a player projectile.
	 * @param projectileId the unique ID of the projectile given by the client
	 * @param context the current behavior context of the active skill
	 * @param branch the current behavior branch context of the active skill
	 * @param lot the LOT of the projectile
	 */
	void RegisterPlayerProjectile(LWOOBJID projectileId, BehaviorContext* context, const BehaviorBranchContext& branch, LOT lot);

	// The projectiles it launched that have not come back yet (a shooting gallery's cannon balls in the air: its
	// "cannonball" group)
	size_t GetManagedProjectileCount() const { return m_managedProjectiles.size(); }

	/**
	 * Wrapper for CalculateBehavior that mimics the call structure in scripts and helps reduce magic numbers
	 * @param skillId the skill to cast
	 * @param target the target of the skill
	 * @param optionalOriginatorID change the originator of the skill
	 * @return if the case succeeded
	 */
	bool CastSkill(const uint32_t skillId, LWOOBJID target = LWOOBJID_EMPTY, const LWOOBJID optionalOriginatorID = LWOOBJID_EMPTY, const int32_t castType = 0);

	/**
	 * Initializes a server-side skill calculation.
	 * @param skillId the skill ID
	 * @param behaviorId the root behavior ID of the skill
	 * @param target the explicit target of the skill
	 * @param ignoreTarget continue the skill calculation even if the target is invalid or no target is found
	 * @param clientInitalized indicates if the skill calculation was initiated by a client skill, ignores some checks
	 * @param originatorOverride an override for the originator of the skill calculation
	 * @return the result of the skill calculation
	 */
	SkillExecutionResult CalculateBehavior(uint32_t skillId, uint32_t behaviorId, LWOOBJID target, bool ignoreTarget = false, bool clientInitalized = false, LWOOBJID originatorOverride = LWOOBJID_EMPTY, const int32_t castType = 0);

	/**
	 * Register a server-side projectile.
	 * @param projectileId the unique ID of the projectile
	 * @param context the current behavior context of the active skill
	 * @param branch the current behavior branch context of the active skill
	 * @param lot the LOT of the projectile
	 * @param maxTime the maximum travel time of the projectile
	 * @param startPosition the start position of the projectile
	 * @param velocity the velocity of the projectile
	 * @param trackTarget whether the projectile should track the target
	 * @param trackRadius the radius of the tracking circle
	 */
	void RegisterCalculatedProjectile(
		LWOOBJID projectileId,
		BehaviorContext* context,
		const BehaviorBranchContext& branch,
		LOT lot,
		const float maxTime,
		const NiPoint3& startPosition,
		const NiPoint3& velocity,
		bool trackTarget,
		float TrackRadius);

	/**
	 * Computes a server-side skill calculation without an associated entity.
	 * @param behaviorId the root behavior ID of the skill
	 * @param target the explicit target of the skill
	 * @param source the explicit source of the skill
	 */
	static void HandleUnmanaged(uint32_t behaviorId, LWOOBJID target, LWOOBJID source = LWOOBJID_EMPTY);

	/**
	 * Calculates a behavior on the server only, without syncing it to clients, for effects the
	 * clients already run on their own (e.g. item set DarkInspiration status effects).
	 * @param behaviorId the root behavior ID of the skill
	 * @param caster the entity the behavior is cast by
	 * @param target the entity the behavior targets
	 */
	static void CalculateUnmanaged(uint32_t behaviorId, LWOOBJID caster, LWOOBJID target);

	/**
	 * Computes a server-side skill uncast calculation without an associated entity.
	 * @param behaviorId the root behavior ID of the skill
	 * @param target the explicit target of the skill
	 */
	static void HandleUnCast(uint32_t behaviorId, LWOOBJID target);

	/**
	 * @returns a unique ID for the next skill calculation
	 */
	uint32_t GetUniqueSkillId();

private:
	/**
	 * All of the active skills mapped by their unique ID.
	 */
	std::multimap<uint32_t, BehaviorContext*> m_managedBehaviors;

	/**
	 * All active projectiles.
	 */
	std::vector<ProjectileSyncEntry> m_managedProjectiles;

	/**
	 * Unique ID counter.
	 */
	uint32_t m_skillUid;

	// Cooldown group -> seconds left, for the player's save
	std::map<int32_t, float> m_CooldownGroups;

	// A temporary skill's casts and seconds left (-1: not limited by that)
	struct TemporarySkill {
		int32_t timesCanCast{ -1 };
		float timeLeft{ -1.0f };
	};
	// The temporary skills (AddTemporarySkill) by skill ID
	std::map<uint32_t, TemporarySkill> m_TemporarySkills;

	// The script casts a client may start once (AllowScriptCast): skill ID -> the targets it may name
	std::map<uint32_t, std::set<LWOOBJID>> m_ScriptCasts;

	// The skill handles of a client's starts that were not cast (see IsClientSkill), so their syncs are dropped too
	std::set<uint32_t> m_SkippedClientHandles;

	// A player's skill set in use, and whether its skills went to the possessed object
	struct SkillSetUse {
		int32_t setId{};
		LWOOBJID possessedId{ LWOOBJID_EMPTY };
		bool skillsGranted{};
	};
	SkillSetUse m_SkillSet;

	// The skills skill sets gave this possessed object (one entry per reference)
	std::multiset<uint32_t> m_SkillSetSkills;

	// The set's skills to the possessed object, or back from it
	void GrantSkillSet();
	void RevokeSkillSet();
	static constexpr size_t SKIPPED_CLIENT_HANDLES_KEPT = 64;

	/**
	 * Cache for looking up a behavior id via a skill ID
	 */
	static std::unordered_map<uint32_t, uint32_t> m_skillBehaviorCache;

	/**
	 * Sync a server-side projectile calculation.
	 * @param entry the projectile information
	 */
	void SyncProjectileCalculation(const ProjectileSyncEntry& entry) const;
};

#endif // SKILLCOMPONENT_H
