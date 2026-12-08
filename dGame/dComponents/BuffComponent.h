#ifndef BUFFCOMPONENT_H
#define BUFFCOMPONENT_H

#include "dCommonVars.h"
#include "RakNetTypes.h"
#include <vector>
#include <unordered_map>
#include <map>
#include "Component.h"
#include "eReplicaComponentType.h"

class Entity;

namespace GameMessages {
	struct RemoveTeamBuffs;
}

/**
 * Extra information on effects to apply after applying a buff, for example whether to buff armor, imag or health and by how much
 */
struct BuffParameter {
	int32_t buffId;
	std::string name;
	float value;
	std::vector<float> values;
	int32_t effectId;
};

/**
 * Meta information about a buff that can be applied, e.g. how long it's applied, who applied it, etc.
 */
struct Buff {
	int32_t id = 0;
	float time = 0;
	float tick = 0;
	float tickTime = 0;
	int32_t stacks = 0;
	LWOOBJID source = 0;
	int32_t behaviorID = 0;
	bool cancelOnDamaged = false;
	bool cancelOnDeath = false;
	bool cancelOnLogout = false;
	bool cancelOnRemoveBuff = false;
	bool cancelOnUi = false;
	bool cancelOnUnequip = false;
	bool cancelOnZone = false;
	bool applyOnTeammates = false;
	// A teammate's copy of a team buff (source is the teammate whose buff it is); not saved
	bool addedByTeammate = false;
	// How many times it was added and not yet removed; it goes when this drops below 1. Signed like the client's,
	// so a count of 0 (saves from before the count was saved) still drops on one removal.
	int32_t refCount = 0;
	// Added with use_ref_count: adding it again counts up. Not saved and not in the construction, as the client
	// only has it from an AddBuff
	bool useRefCount = false;
	// The duration it was added with; adding it again restarts this (0: no time limit)
	float duration = 0;
	// Loaded from the save and not yet added again while the character loads: the first add takes it over with a
	// fresh count, as equipped items add their buffs again on every load (see SettleSavedBuffs)
	bool fromSave = false;
};

/**
 * Allows for the application of buffs to the parent entity, altering health, armor and imagination.
 */
class BuffComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::BUFF;

	explicit BuffComponent(Entity* parent, const int32_t componentID);

	~BuffComponent();

	Entity* GetParent() const;

	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;

	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	void Run(float deltaTime) override;

	/**
	 * Applies a buff to the parent entity
	 * @param id the id of the buff to apply
	 * @param duration the duration of the buff in seconds
	 * @param source an optional source entity that cast the buff
	 * @param addImmunity client flag
	 * @param cancelOnDamaged client flag to indicate that the buff should disappear when damaged
	 * @param cancelOnDeath client flag to indicate that the buff should disappear when dying
	 * @param cancelOnLogout client flag to indicate that the buff should disappear when logging out
	 * @param cancelOnRemoveBuff client flag to indicate that the buff should disappear when a concrete GM to do so comes around
	 * @param cancelOnUi client flag to indicate that the buff should disappear when interacting with UI
	 * @param cancelOnUnequip client flag to indicate that the buff should disappear when the triggering item is unequipped
	 * @param cancelOnZone client flag to indicate that the buff should disappear when changing zones
	 */
	void ApplyBuff(int32_t id, float duration, LWOOBJID source, bool addImmunity = false, bool cancelOnDamaged = false,
		bool cancelOnDeath = true, bool cancelOnLogout = false, bool cancelOnRemoveBuff = true,
		bool cancelOnUi = false, bool cancelOnUnequip = false, bool cancelOnZone = false, bool applyOnTeammates = false,
		bool addedByTeammate = false, bool useRefCount = false);

	void ApplyBuffFx(uint32_t buffId, const BuffParameter& buffName);
	void RemoveBuffFx(uint32_t buffId, const BuffParameter& buffName);

	/**
	 * Counts a buff down and removes it, reversing its effects, once its count drops below 1
	 * @param id the id of the buff to remove
	 * @param fromUnEquip an item was unequipped: only a buff added with cancelOnUnequip counts down
	 * @param removeImmunity whether or not to remove immunity on removing the buff
	 * @param ignoreRefCount remove it whatever its count (death, expiry)
	 * @param fromRemoveBehavior a RemoveBuff behavior: only a buff added with cancelOnRemoveBuff counts down
	 */
	void RemoveBuff(int32_t id, bool fromUnEquip = false, bool removeImmunity = false, bool ignoreRefCount = false,
		bool fromRemoveBehavior = false);

	/**
	 * The player's team broke up for them: their copies of teammates' team buffs count down, as the client does on
	 * its own (RemoveTeamBuffs is a local message there, so nothing is sent)
	 */
	bool OnRemoveTeamBuffs(GameMessages::RemoveTeamBuffs& msg);

	/**
	 * Called once a loading character's equipment has added its buffs again, before its construction is sent.
	 * Saved buffs nothing added again stay as saved. The construction does not carry use_ref_count, so, like the
	 * client, no buff counts up when added again until it is removed and added anew.
	 */
	void SettleSavedBuffs();

	// The count of a buff the entity has, 0 without it
	int32_t GetRefCount(int32_t id) const;

	/**
	 * Returns whether or not the entity has a buff identified by `id`
	 * @param id the id of the buff to find
	 * @return whether or not the entity has a buff with the specified id active
	 */
	bool HasBuff(int32_t id);

	/**
	 * Applies the effects of the buffs on the entity, e.g.: changing armor, health, imag, etc.
	 * @param id the id of the buff effects to apply
	 */
	void ApplyBuffEffect(int32_t id);

	/**
	 * Reverses the effects of the applied buff
	 * @param id the id of the buff for which to remove the effects
	 */
	void RemoveBuffEffect(int32_t id);

	/**
	 * Removes all buffs for the entity and reverses all of their effects
	 */
	void RemoveAllBuffs();

	/**
	 * Removes all buffs for the entity and reverses all of their effects
	 */
	void Reset();

	/**
	 * Applies all effects for all buffs, active or not, again
	 */
	void ReApplyBuffs();

	/**
	 * Gets all the parameters (= effects), for the buffs that belong to this component
	 * @param buffId
	 * @return
	 */
	const std::vector<BuffParameter>& GetBuffParameters(int32_t buffId);

	// A buff's duration in whole milliseconds for AddBuff (1.5 s is 1500 ms), 0 for a buff without one
	static uint32_t DurationMs(float durationSecs);

private:
	void RemoveBuff(int32_t id, bool fromUnEquip, bool removeImmunity, bool ignoreRefCount, bool fromRemoveBehavior,
		bool notifyClients);

	/**
	 * The currently active buffs
	 */
	std::map<int32_t, Buff> m_Buffs;

	// Buffs to remove at the end of the update frame.
	std::set<int32_t> m_BuffsToRemove;

	/**
	 * Parameters (=effects) for each buff
	 */
	static std::unordered_map<int32_t, std::vector<BuffParameter>> m_Cache;
};

#endif // BUFFCOMPONENT_H
