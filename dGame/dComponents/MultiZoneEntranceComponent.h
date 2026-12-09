#pragma once

#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

#include <set>

namespace GameMessages {
	struct EnterProperty1;
}

/**
 * Component that handles the LUP/WBL rocket launchpad that can be interacted with to travel to WBL worlds.
  *
 */
class MultiZoneEntranceComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::MULTI_ZONE_ENTRANCE;

	/**
	 * Constructor for this component, builds the m_LUPWorlds vector
	 * @param parent parent that contains this component
	 */
	MultiZoneEntranceComponent(Entity* parent, const int32_t componentID);
	~MultiZoneEntranceComponent() override;

	void LoadConfigData() override;

	/**
	 * Handles a RequestUse from some entity, preparing it for launch to some other world
	 * @param originator the entity that triggered the event
	 */
	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	/**
	 * Handles a RequestUse from some entity, preparing it for launch to some other world
	 * @param originator the entity that triggered the event
	 * @param index index of the world that was selected
	 */
	void OnSelectWorld(Entity* originator, uint32_t index);

	// The world menu was shown to the player (they used the entrance): only then does the entrance take their choice
	void ShowMenuTo(const Entity& player) { m_MenuShownTo.insert(player.GetObjectID()); }
	bool IsMenuShownTo(const Entity& player) const { return m_MenuShownTo.contains(player.GetObjectID()); }

	// The player picked a world in the menu this entrance showed them (EnterProperty1). Only the player that sent it.
	bool MsgEnterProperty1(GameMessages::NetGameMsgEvent<GameMessages::EnterProperty1>& event);
private:
	// The players the world menu was shown to
	std::set<LWOOBJID> m_MenuShownTo;

	/**
	 * vector of the LUP World Zone IDs, built from CDServer's LUPZoneIDs table
	 */
	std::vector<LWOMAPID> m_LUPWorlds{};
};
