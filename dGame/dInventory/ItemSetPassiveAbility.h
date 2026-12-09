#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "dCommonVars.h"

class Entity;
class ItemSet;

enum class PassiveAbilityTrigger
{
	StatChanged, // A stat condition of the set's script is met (see ItemSetStatTrigger)
	EnemySmashed, // Enemy is smashed
};

/** The stat a set's stat trigger watches */
enum class SetTriggerStat : uint8_t
{
	Health,
	Armor,
	Imagination,
};

/** How a set's stat trigger compares the stat to its value */
enum class SetTriggerOperator : uint8_t
{
	Less,
	LessEqual,
	Greater,
	GreaterEqual,
	Equal,
	NotEqual,
};

/**
 * What a stat-triggered set ability does, as set up by one of the client's
 * res/scripts/equipmenttriggers item scripts (read from the client, see ReadStatTriggerScript).
 */
struct ItemSetStatTrigger {
	SetTriggerStat stat; // the "trigger" var's Stat
	SetTriggerOperator op; // the "trigger" var's Operator
	float value; // the "trigger" var's Value
	uint32_t skillID; // the "skillID" var
	uint32_t itemsRequired; // the "itemsRequired" var
	uint32_t setID; // the "skillSet" var: the ItemSets row the script belongs to
	float cooldown; // the "factionCooldownTime" var; 0 for scripts without "isFactionSkill"

	/** Whether a stat value meets the trigger's condition */
	bool IsMet(SetTriggerStat changedStat, int32_t statValue) const;
};

/**
 * One set skill that runs when the wearer smashes something: a skill in the set's
 * ItemSetSkills whose root behavior is DarkInspiration (the client's "OnKillFactionBehavior").
 */
struct ItemSetOnKillSkill {
	uint32_t itemsRequired; // the skillSetWithN tier the skill comes from
	uint32_t skillID;
	uint32_t behaviorID;
};

/**
 * Passive abilities that belong to an item set, activated when a PassiveAbilityTrigger condition is met
 */
class ItemSetPassiveAbility
{
public:
	ItemSetPassiveAbility(PassiveAbilityTrigger trigger, Entity* parent, ItemSet* itemSet);
	void Update(float deltaTime);

	/**
	 * Attempts to trigger a passive ability for this item set, if this is the wrong trigger this is a no-op
	 * @param trigger the trigger to attempt to fire
	 */
	void Trigger(PassiveAbilityTrigger trigger, Entity* target = nullptr);

	/**
	 * Attempts to trigger a stat ability for a stat update, a no-op unless it watches that stat and its condition is met
	 * @param stat the stat that was updated
	 * @param value the stat after the update
	 */
	void TriggerStat(SetTriggerStat stat, int32_t value);

	/**
	 * Activates the passive ability
	 */
	void Activate(Entity* target = nullptr);

	/**
	 * Finds all the passive abilities of an item set, from the CDClient and the item scripts on its items
	 * @param itemSetID the item set to find abilities for
	 * @param items the LOTs in the set (ItemSets.itemIDs)
	 * @param skillSets the skills of each skillSetWithN tier, index 0 being skillSetWith2
	 * @param parent the parent to add to the passive abilities
	 * @param itemSet the item set to add to the passive abilities
	 * @return the passive abilities for the provided item set
	 */
	static std::vector<ItemSetPassiveAbility> FindAbilities(uint32_t itemSetID, const std::vector<LOT>& items, const std::array<std::vector<uint32_t>, 5>& skillSets, Entity* parent, ItemSet* itemSet);

	/**
	 * The stat triggers the set's items carry. The live server set these up in the equipmenttriggers
	 * item scripts, which are linked to the items through their ScriptComponent.
	 */
	static std::vector<ItemSetStatTrigger> FindStatTriggers(uint32_t itemSetID, const std::vector<LOT>& items);

	/**
	 * The on-kill skills among the set's skills: those whose root behavior is DarkInspiration.
	 */
	static std::vector<ItemSetOnKillSkill> FindOnKillSkills(const std::array<std::vector<uint32_t>, 5>& skillSets);

	/**
	 * The trigger an equipmenttriggers script sets up, by the script's file name (any path, any case). The script is
	 * read from the client's res/scripts/equipmenttriggers once; when the client has no such script, a warning is
	 * logged once and no set has stat triggers.
	 * @return nullptr when the script is not a set stat trigger
	 */
	static const ItemSetStatTrigger* GetStatTriggerForScript(std::string_view scriptName);

	/**
	 * Reads the trigger out of the text of a script that runs skillSetTriggerTemplate: its "trigger" (Stat, Operator,
	 * Value), "skillID", "itemsRequired" and "skillSet" vars, and "factionCooldownTime" when "isFactionSkill" is true.
	 * @return nullopt when the script is not a set stat trigger or a var is missing or unknown
	 */
	static std::optional<ItemSetStatTrigger> ParseStatTriggerScript(std::string_view text);

	/** Forgets the scripts read so far, so the next lookup reads them again */
	static void ClearStatTriggerCache();

private:
	void OnEnemySmashed(Entity* target);

	/**
	 * The means of triggering this ability
	 */
	PassiveAbilityTrigger m_Trigger;

	/**
	 * What a stat trigger does, unused for EnemySmashed
	 */
	ItemSetStatTrigger m_StatTrigger{};

	/**
	 * The skills an EnemySmashed ability runs
	 */
	std::vector<ItemSetOnKillSkill> m_OnKillSkills;

	/**
	 * The owner of this ability
	 */
	Entity* m_Parent;

	/**
	 * The item set this ability belongs to
	 */
	ItemSet* m_ItemSet;

	/**
	 * The cooldown on this ability until it can be activated again
	 */
	float m_Cooldown;
};
