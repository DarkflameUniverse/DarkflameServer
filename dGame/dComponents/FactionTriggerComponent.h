#ifndef FACTIONTRIGGERCOMPONENT_H
#define FACTIONTRIGGERCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct CheckTriggersAndFireIfNeeded;
}

/**
 * Faction trigger, as the client's LWOFactionTriggerComponent. The client makes it from the registry (the items that
 * carry a stat trigger) and gives it to its own local player; DLU adds it to a player with a user (DoObjectPreLoad).
 * Nothing of it is sent in a construction. It answers CheckTriggersAndFireIfNeeded (the destroyable sends one per
 * health, armor and imagination update) by running the stat triggers of the equipped item sets.
 */
class FactionTriggerComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::FACTION_TRIGGER;

	FactionTriggerComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}

	void Startup() override;

	bool MsgCheckTriggersAndFireIfNeeded(GameMessages::CheckTriggersAndFireIfNeeded& check);
};

#endif // FACTIONTRIGGERCOMPONENT_H
