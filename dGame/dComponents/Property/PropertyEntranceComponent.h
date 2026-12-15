#pragma once

#include <map>
#include <optional>
#include <set>

#include "Component.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "PropertyMessages.h"
#include "eReplicaComponentType.h"

/**
 * Represents the launch pad that's used to select and browse properties
 */
class PropertyEntranceComponent final : public Component {
public:
	explicit PropertyEntranceComponent(Entity* parent, const int32_t componentID);
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROPERTY_ENTRANCE;

	void LoadDataFromTemplate() override;

	/**
	 * Handles a RequestUse for some other entity, rendering the property browse menu
	 * @param entity the entity that triggered the event
	 */
	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	/**
	 * Handles the event triggered when the entity selects a property to visit and makes the entity to there
	 * @param entity the entity that triggered the event
	 * @param index the index of the property property
	 * @param returnToZone whether or not the entity wishes to go back to the launch zone
	 * @param sysAddr the address to send gamemessage responses to
	 */
	void OnEnterProperty(Entity* entity, uint32_t index, bool returnToZone, const SystemAddress& sysAddr);

	// The player left the property browser without launching (FireEventServerSide "CancelLaunch"): the rocket that
	// OnRequestUse put in their hands is taken off again
	static void CancelLaunch(Entity& player);

	// Whether this entrance leads to a Headspace (its map's PropertyTemplate row has type 3)
	bool IsHeadspaceEntrance() const;

	// The Headspace picker this entrance showed was answered: the player's rocket goes to the chosen Headspace (their
	// own instance of it); a Cancel takes the rocket off again, as leaving the property menu does
	void OnHeadspacePicked(Entity& player, std::optional<LWOMAPID> chosen);

	// True when the property browser asked for the friends list (the reply's wasFriends says so)
	static bool IsFriendsSort(int32_t sortMethod);

	// Whether a listed property may be entered: public ones by everybody, friends-only ones by the owner's friends.
	// The friends list also shows the closed ones (the client draws their lock), so the selection is checked here.
	static bool CanVisit(uint32_t accessType, bool isFriend);

	/**
	 * Handles a request for information on available properties when an entity lands on the property
	 * @param entity the entity that triggered the event
	 * @param includeNullAddress unused
	 * @param includeNullDescription unused
	 * @param playerOwn only query properties owned by the entity
	 * @param updateUi unused
	 * @param numResults unused
	 * @param lReputationTime unused
	 * @param sortMethod unused
	 * @param startIndex the minimum index to start the query off
	 * @param filterText property names to search for
	 * @param sysAddr the address to send gamemessage responses to
	 */
	void OnPropertyEntranceSync(Entity* entity, bool includeNullAddress, bool includeNullDescription, bool playerOwn, bool updateUi, int32_t numResults, int32_t lReputationTime, int32_t sortMethod, int32_t startIndex, std::string filterText, const SystemAddress& sysAddr);

	/**
	 * Returns the name of this property
	 * @return the name of this property
	 */
	[[nodiscard]] std::string GetPropertyName() const { return m_PropertyName; };

	/**
	 * Returns the map ID for this property
	 * @return the map ID for this property
	 */
	[[nodiscard]] LWOMAPID GetMapID() const noexcept { return m_MapID; };

	// The property menu was shown to the player (they used the entrance): only then does the entrance answer their
	// browsing and their choice
	void ShowMenuTo(const Entity& player) { m_MenuShownTo.insert(player.GetObjectID()); }
	bool IsMenuShownTo(const Entity& player) const { return m_MenuShownTo.contains(player.GetObjectID()); }

	// The player browses the properties (PropertyEntranceSync) or picks one (EnterProperty1) in the menu this entrance
	// showed them. Only the player that sent it, and not before they used the entrance.
	bool MsgPropertyEntranceSync(GameMessages::NetGameMsgEvent<GameMessages::PropertyEntranceSync>& event);
	bool MsgEnterProperty1(GameMessages::NetGameMsgEvent<GameMessages::EnterProperty1>& event);

private:
	// The players the property menu was shown to
	std::set<LWOOBJID> m_MenuShownTo;

	/**
	 * Cache of property information that was queried for property launched, indexed by property ID
	 */
	std::map<LWOOBJID, std::vector<GameMessages::PropertySelectQuery::PropertyInfo>> propertyQueries;

	/**
	 * The custom name for this property
	 */
	std::string m_PropertyName;

	/**
	 * The base map ID for this property (Avant Grove, etc).
	 */
	LWOMAPID m_MapID;
};
