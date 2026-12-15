#ifndef FACTIONTRIGGERCOMPONENT_H
#define FACTIONTRIGGERCOMPONENT_H

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"
#include "eStatTrigger.h"

#include <string>
#include <vector>

namespace GameMessages {
	struct AddStatTrigger;
	struct AddStatTriggerChild;
	struct CheckTriggersAndFireIfNeeded;
	struct ItemEquipped;
}

/**
 * Faction trigger, as the client's LWOFactionTriggerComponent.
 * - On an item object (item LOTs with component 72): tells its scripts when the item's equipped state changes
 *   (FactionTriggerItemEquipped / Unequipped), and keeps the stat triggers its scripts add (AddStatTrigger), checked
 *   on its owner's stat changes while the item is equipped and the owner's inventory is ready.
 * - On a player (DLU adds one, DoObjectPreLoad): answers CheckTriggersAndFireIfNeeded (the destroyable sends one per
 *   health, armor and imagination update) by running the equipped item sets' stat triggers and passing the check on
 *   to the item objects that added stat triggers (AddStatTriggerChild).
 * Nothing of it is sent in a construction.
 */
class FactionTriggerComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::FACTION_TRIGGER;
	// StatEventTriggered is posted to the item this long after the stat change
	static constexpr float STAT_EVENT_DELAY = 1.0f;

	struct StatTrigger {
		std::string name;
		eStatTriggerStat stat{ eStatTriggerStat::INVALID_STAT };
		eStatTriggerOperator op{ eStatTriggerOperator::INVALID_OPER };
		int32_t value{};
		bool isPercent{};
	};

	FactionTriggerComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}

	void Startup() override;

	bool MsgCheckTriggersAndFireIfNeeded(GameMessages::CheckTriggersAndFireIfNeeded& check);
	bool MsgItemEquipped(GameMessages::ItemEquipped& msg);
	bool MsgAddStatTrigger(GameMessages::AddStatTrigger& msg);
	bool MsgAddStatTriggerChild(GameMessages::AddStatTriggerChild& msg);

	// Whether a trigger's condition holds for a stat value (IsPercent: value * 100 / total, never with no total)
	static bool Holds(const StatTrigger& trigger, int32_t statValue, int32_t totalValue);

	const std::vector<StatTrigger>& GetStatTriggers() const { return m_StatTriggers; }
	const std::vector<LWOOBJID>& GetStatTriggerChildren() const { return m_StatTriggerChildren; }
	bool IsEquipped() const { return m_Equipped; }

private:
	std::vector<StatTrigger> m_StatTriggers;
	std::vector<LWOOBJID> m_StatTriggerChildren;
	bool m_Equipped = false;
};

#endif // FACTIONTRIGGERCOMPONENT_H
