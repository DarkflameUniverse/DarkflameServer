#include "PropertyEntranceComponent.h"
#include "ObjectMessages.h"

#include "CDPropertyEntranceComponentTable.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "HeadspacePicker.h"
#include "PropertyTemplateRules.h"

#include "Character.h"
#include "Database.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "RocketLaunchpadControlComponent.h"
#include "CharacterComponent.h"
#include "UserManager.h"
#include "Logger.h"
#include "Amf3.h"
#include "eObjectBits.h"
#include "eGameMasterLevel.h"
#include "ePropertySortType.h"
#include "User.h"

PropertyEntranceComponent::PropertyEntranceComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PropertyEntranceComponent::OnRequestUse);
	RegisterMsg(&PropertyEntranceComponent::MsgPropertyEntranceSync);
	RegisterMsg(&PropertyEntranceComponent::MsgEnterProperty1);
	this->propertyQueries = {};
}

// The PropertyEntranceComponent row
void PropertyEntranceComponent::LoadDataFromTemplate() {
	auto table = CDClientManager::GetTable<CDPropertyEntranceComponentTable>();
	const auto& entry = table->GetByID(m_ComponentID);

	this->m_MapID = entry.mapID;
	this->m_PropertyName = entry.propertyName;
}

bool PropertyEntranceComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const entity = event.user;
	auto* characterComponent = entity->GetComponent<CharacterComponent>();
	if (!characterComponent) return true;

	auto* rocket = entity->GetComponent<CharacterComponent>()->RocketEquip(entity);
	if (!rocket) return true;

	// A player with no Headspace picks one first; the property menu is for visiting theirs and their friends'
	const auto* const character = entity->GetCharacter();
	if (IsHeadspaceEntrance() && character && !HeadspacePicker::OwnsHeadspace(character->GetPropertyCloneID()) &&
		HeadspacePicker::Show(*entity, *m_Parent, m_MapID)) {
		return true;
	}

	ShowMenuTo(*entity);
	GameMessages::PropertyEntranceBegin msg;
	msg.target = m_Parent->GetObjectID();
	msg.Send(entity->GetSystemAddress());

	AMFArrayValue args;

	args.Insert("state", "property_menu");

	GameMessages::UIMessageServerToSingleClient uiMessage;
	uiMessage.target = entity->GetObjectID();
	uiMessage.strMessageName = "pushGameState";
	uiMessage.args = std::move(args);
	uiMessage.SendToClient(entity->GetSystemAddress());
	return true;
}

bool PropertyEntranceComponent::MsgPropertyEntranceSync(GameMessages::NetGameMsgEvent<GameMessages::PropertyEntranceSync>& event) {
	auto* const player = event.sender;
	if (!player || !IsMenuShownTo(*player)) return false;
	const auto& msg = event.msg;
	OnPropertyEntranceSync(player, msg.includeNullAddress, msg.includeNullDescription, msg.playersOwn, msg.updateUI, msg.numResults, msg.reputationTime, msg.sortMethod, msg.startIndex, msg.filterText, event.sysAddr);
	return true;
}

bool PropertyEntranceComponent::MsgEnterProperty1(GameMessages::NetGameMsgEvent<GameMessages::EnterProperty1>& event) {
	auto* const player = event.sender;
	if (!player || !IsMenuShownTo(*player)) return false;
	OnEnterProperty(player, static_cast<uint32_t>(event.msg.index), event.msg.returnToZone, event.sysAddr);
	return true;
}

void PropertyEntranceComponent::CancelLaunch(Entity& player) {
	auto* const characterComponent = player.GetComponent<CharacterComponent>();
	if (characterComponent) characterComponent->RocketUnEquip(&player);
}

bool PropertyEntranceComponent::IsHeadspaceEntrance() const {
	return PropertyTemplateRules::IsHeadspace(CDClientManager::GetTable<CDPropertyTemplateTable>()->GetByMapID(m_MapID).type);
}

void PropertyEntranceComponent::OnHeadspacePicked(Entity& player, const std::optional<LWOMAPID> chosen) {
	if (!chosen) {
		CancelLaunch(player);
		return;
	}

	auto* const launcher = m_Parent->GetComponent<RocketLaunchpadControlComponent>();
	const auto* const character = player.GetCharacter();
	if (!launcher || !character) return;

	const LWOCLONEID cloneId = character->GetPropertyCloneID();
	launcher->SetSelectedCloneId(player.GetObjectID(), cloneId);
	launcher->Launch(&player, *chosen, cloneId);
}

bool PropertyEntranceComponent::IsFriendsSort(const int32_t sortMethod) {
	return sortMethod == SORT_TYPE_FEATURED || sortMethod == SORT_TYPE_FRIENDS;
}

bool PropertyEntranceComponent::CanVisit(const uint32_t accessType, const bool isFriend) {
	if (accessType >= static_cast<uint32_t>(PropertyPrivacyOption::Public)) return true;
	return isFriend && accessType >= static_cast<uint32_t>(PropertyPrivacyOption::Friends);
}

void PropertyEntranceComponent::OnEnterProperty(Entity* entity, uint32_t index, bool returnToZone, const SystemAddress& sysAddr) {
	LWOCLONEID cloneId = 0;

	if (index == -1 && !returnToZone) {
		cloneId = entity->GetCharacter()->GetPropertyCloneID();
	} else if (index == -1 && returnToZone) {
		cloneId = 0;
	} else if (index >= 0) {
		// Increment index once here because the first index of other player properties is 2 in the propertyQueries cache.
		index++;

		const auto& pair = propertyQueries.find(entity->GetObjectID());

		if (pair == propertyQueries.end()) return;

		const auto& query = pair->second;

		if (index >= query.size()) return;

		// The friends list also holds properties the player may not visit (private ones, and those of the account's
		// other characters); the client draws a lock on them. Selecting one anyway goes nowhere.
		if (!CanVisit(query[index].accessType, query[index].isFriend)) {
			LOG("Player %llu selected property clone %u, which is not open to them", entity->GetObjectID(), query[index].cloneId);
			return;
		}

		cloneId = query[index].cloneId;
	}

	auto* launcher = m_Parent->GetComponent<RocketLaunchpadControlComponent>();

	if (launcher == nullptr) {
		return;
	}

	launcher->SetSelectedCloneId(entity->GetObjectID(), cloneId);

	launcher->Launch(entity, launcher->GetTargetZone(), cloneId);
}

void PropertyEntranceComponent::OnPropertyEntranceSync(Entity* entity, bool includeNullAddress, bool includeNullDescription, bool playerOwn, bool updateUi, int32_t numResults, int32_t lReputationTime, int32_t sortMethod, int32_t startIndex, std::string filterText, const SystemAddress& sysAddr) {
	const auto* const character = entity->GetCharacter();
	if (!character) return;
	const auto* const user = character->GetParentUser();
	if (!user) return;

	auto& entries = propertyQueries[entity->GetObjectID()];
	entries.clear();
	// Player property goes in index 1 of the vector.  This is how the client expects it.
	const auto playerProperty = Database::Get()->GetPropertyInfo(m_MapID, character->GetPropertyCloneID());

	// If the player has a property this query will have a single result.
	auto& playerEntry = entries.emplace_back();
	if (playerProperty.has_value()) {
		playerEntry.ownerName = GeneralUtils::UTF8ToUTF16(character->GetName());
		playerEntry.isBff = true;
		playerEntry.isFriend = true;
		playerEntry.isAlt = true;
		playerEntry.isOwned = true;
		playerEntry.cloneId = playerProperty->cloneId;
		playerEntry.name = GeneralUtils::UTF8ToUTF16(playerProperty->name);
		playerEntry.description = GeneralUtils::UTF8ToUTF16(playerProperty->description);
		playerEntry.accessType = playerProperty->privacyOption;
		playerEntry.isModApproved = playerProperty->modApproved;
		playerEntry.dateLastPublished = playerProperty->lastUpdatedTime;
		playerEntry.reputation = playerProperty->reputation;
		playerEntry.performanceCost = playerProperty->performanceCost;
		auto& entry = playerEntry;
	} else {
		playerEntry.ownerName = GeneralUtils::UTF8ToUTF16(character->GetName());
		playerEntry.isBff = true;
		playerEntry.isFriend = true;
		playerEntry.isAlt = false;
		playerEntry.isOwned = false;
		playerEntry.cloneId = character->GetPropertyCloneID();
		playerEntry.name = u"";
		playerEntry.description = u"";
		playerEntry.accessType = 0;
		playerEntry.isModApproved = false;
		playerEntry.dateLastPublished = 0;
		playerEntry.reputation = 0;
		playerEntry.performanceCost = 0.0f;
	}

	IProperty::PropertyLookup propertyLookup;
	propertyLookup.mapId = m_MapID;
	propertyLookup.searchString = filterText;
	propertyLookup.includeNullName = includeNullAddress;
	propertyLookup.includeNullDescription = includeNullDescription;
	propertyLookup.sortChoice = static_cast<ePropertySortType>(sortMethod);
	// Live listed every property of the player's friends and of the account's other characters in the friends list,
	// whatever its access type (64 friend entries with accessType 0 in the captured replies); the client locks the
	// ones that are closed. The other lists only hold public properties.
	propertyLookup.playerSort = static_cast<uint32_t>(IsFriendsSort(sortMethod) ? PropertyPrivacyOption::Private : PropertyPrivacyOption::Public);
	propertyLookup.playerId = character->GetID();
	propertyLookup.numResults = numResults;
	propertyLookup.startIndex = startIndex;

	const auto lookupResult = Database::Get()->GetProperties(propertyLookup);

	for (const auto& propertyEntry : lookupResult.entries) {
		const auto owner = propertyEntry.ownerId;
		const auto otherCharacter = Database::Get()->GetCharacterInfo(owner);
		if (!otherCharacter.has_value()) {
			LOG("Failed to find property owner name for %llu!", owner);
			continue;
		}
		auto& entry = entries.emplace_back();

		// Live: only the first entry (the player's own property) is ever marked as owned
		entry.isOwned = false;
		entry.ownerName = GeneralUtils::UTF8ToUTF16(otherCharacter->name);
		entry.cloneId = propertyEntry.cloneId;
		entry.name = GeneralUtils::UTF8ToUTF16(propertyEntry.name);
		entry.description = GeneralUtils::UTF8ToUTF16(propertyEntry.description);
		entry.accessType = propertyEntry.privacyOption;
		entry.isModApproved = propertyEntry.modApproved;
		entry.dateLastPublished = propertyEntry.lastUpdatedTime;
		entry.reputation = propertyEntry.reputation;
		entry.performanceCost = propertyEntry.performanceCost;
		entry.isBff = false;
		entry.isFriend = false;
		// Query to get friend and best friend fields
		const auto friendCheck = Database::Get()->GetBestFriendStatus(character->GetID(), owner);
		// If we got a result than the two players are friends.
		if (friendCheck.has_value()) {
			entry.isFriend = true;
			entry.isBff = friendCheck->bestFriendStatus == 3;
		}

		if (!entry.isModApproved && entity->GetGMLevel() >= eGameMasterLevel::LEAD_MODERATOR) {
			entry.name = u"[AWAITING APPROVAL]";
			entry.description = u"[AWAITING APPROVAL]";
			entry.isModApproved = true;
		}

		// Query to determine whether this property is an alt character of the entity.
		for (const auto charid : Database::Get()->GetAccountCharacterIds(user->GetAccountID())) {
			entry.isAlt = charid == owner;
			if (entry.isAlt) break;
		}
	}

	// Query here is to figure out whether or not to display the button to go to the next page or not.
	GameMessages::PropertySelectQuery query;
	query.target = m_Parent->GetObjectID();
	query.navOffset = startIndex;
	query.thereAreMore = lookupResult.totalEntriesMatchingQuery - (startIndex + numResults) > 0;
	query.cloneId = character->GetPropertyCloneID();
	query.hasFeaturedProperty = false;
	// Live: 1 on every reply to a friends query (sort 5), 0 on the replies to sort 1 and 3
	query.wasFriends = IsFriendsSort(sortMethod);
	query.properties = entries;
	query.Send(sysAddr);
}
