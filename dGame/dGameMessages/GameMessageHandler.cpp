/*
 * Darkflame Universe
 * Copyright 2018
 */

#include "GameMessageHandler.h"
#include "WorldMigration.h"
#include "MissionComponent.h"
#include "BitStreamUtils.h"
#include "dServer.h"
#include "RakNetworkFactory.h"
#include <future>
#include <set>
#include "User.h"
#include "UserManager.h"
#include "BitStream.h"
#include "RakPeer.h"
#include "DestroyableComponent.h"
#include "InventoryComponent.h"
#include "Character.h"
#include "ControllablePhysicsComponent.h"
#include "dZoneManager.h"
#include "CppScripts.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDSkillBehaviorTable.h"
#include "SkillComponent.h"
#include "RacingControlComponent.h"
#include "ActivityMessages.h"
#include "BuildingMessages.h"
#include "RacingMessages.h"
#include "MissionMessages.h"
#include "CombatMessages.h"
#include "SkillMessages.h"
#include "TradeMessages.h"
#include "VendorMessages.h"
#include "EffectsMessages.h"
#include "InventoryMessages.h"
#include "ReceivedMsg.h"
#include "PetMessages.h"
#include "PropertyMessages.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "PlayerMessages.h"
#include "QuickBuildMessages.h"
#include "ZoneMessages.h"
#include "eMissionTaskType.h"
#include "eReplicaComponentType.h"
#include "ServiceType.h"
#include "MessageType/Game.h"
#include "ePlayerFlag.h"
#include "dConfig.h"
#include "GhostComponent.h"
#include "eGameMasterLevel.h"
#include "StringifiedEnum.h"
#include "MessageInspector.h"

namespace {
	using enum MessageType::Game;
	using namespace GameMessages;
	using MessageCreator = std::function<std::unique_ptr<GameMessages::NetGameMsg>()>;
	std::map<MessageType::Game, MessageCreator> g_MessageHandlers = {
		{ REQUEST_USE, []() { return std::make_unique<Received<RequestUse>>(); }},
		{ REQUEST_SERVER_OBJECT_INFO, []() { return std::make_unique<Received<RequestServerObjectInfo>>(); } },
		{ SHOOTING_GALLERY_FIRE, []() { return std::make_unique<Received<ShootingGalleryFire>>(); } },
		{ PICKUP_ITEM, []() { return std::make_unique<Received<PickupItem>>(); } },
		{ REQUEST_ACTIVITY_EXIT, []() { return std::make_unique<Received<RequestActivityExit>>(); } },

		// Racing
		{ MODULE_ASSEMBLY_QUERY_DATA, []() { return std::make_unique<Received<ModuleAssemblyQueryData>>(); } },
		{ VEHICLE_SET_WHEEL_LOCK_STATE, []() { return std::make_unique<Received<VehicleSetWheelLockState>>(); } },
		{ MODULAR_ASSEMBLY_NIF_COMPLETED, []() { return std::make_unique<Received<ModularAssemblyNIFCompleted>>(); } },
		{ RACING_CLIENT_READY, []() { return std::make_unique<Received<RacingClientReady>>(); } },
		{ NOTIFY_SERVER_VEHICLE_ADD_PASSIVE_BOOST_ACTION, []() { return std::make_unique<Received<VehicleNotifyServerAddPassiveBoostAction>>(); } },
		{ NOTIFY_SERVER_VEHICLE_REMOVE_PASSIVE_BOOST_ACTION, []() { return std::make_unique<Received<VehicleNotifyServerRemovePassiveBoostAction>>(); } },
		{ RACING_PLAYER_INFO_RESET_FINISHED, []() { return std::make_unique<Received<RacingPlayerInfoResetFinished>>(); } },
		{ VEHICLE_NOTIFY_HIT_IMAGINATION_SERVER, []() { return std::make_unique<Received<VehicleNotifyHitImaginationServer>>(); } },

		// Missions, flags, collectibles
		{ RESPOND_TO_MISSION, []() { return std::make_unique<Received<RespondToMission>>(); } },
		{ MISSION_DIALOGUE_OK, []() { return std::make_unique<Received<MissionDialogueOK>>(); } },
		{ REQUEST_LINKED_MISSION, []() { return std::make_unique<Received<RequestLinkedMission>>(); } },
		{ SET_FLAG, []() { return std::make_unique<Received<SetFlag>>(); } },
		{ HAS_BEEN_COLLECTED, []() { return std::make_unique<Received<HasBeenCollected>>(); } },
		{ SET_MISSION_TYPE_STATE, []() { return std::make_unique<Received<SetMissionTypeState>>(); } },
		{ SET_MISSION_VIEWED, []() { return std::make_unique<Received<SetMissionViewed>>(); } },

		// Effects, emotes, cinematics, UI
		{ PLAY_EMOTE, []() { return std::make_unique<Received<PlayEmote>>(); } },
		{ MESSAGE_BOX_RESPOND, []() { return std::make_unique<Received<MessageBoxRespond>>(); } },
		{ CELEBRATION_COMPLETED, []() { return std::make_unique<Received<CelebrationCompleted>>(); } },
		{ CHOICE_BOX_RESPOND, []() { return std::make_unique<Received<ChoiceBoxRespond>>(); } },
		{ CINEMATIC_UPDATE, []() { return std::make_unique<Received<CinematicUpdate>>(); } },

		// Inventory and items
		{ EQUIP_INVENTORY, []() { return std::make_unique<Received<EquipInventory>>(); } },
		{ UN_EQUIP_INVENTORY, []() { return std::make_unique<Received<UnEquipInventory>>(); } },
		{ REMOVE_ITEM_FROM_INVENTORY, []() { return std::make_unique<Received<RemoveItemFromInventory>>(); } },
		{ MOVE_ITEM_IN_INVENTORY, []() { return std::make_unique<Received<MoveItemInInventory>>(); } },
		{ MOVE_ITEM_BETWEEN_INVENTORY_TYPES, []() { return std::make_unique<Received<MoveItemBetweenInventoryTypes>>(); } },
		{ REQUEST_MOVE_ITEM_BETWEEN_INVENTORY_TYPES, []() { return std::make_unique<Received<RequestMoveItemBetweenInventoryTypes>>(); } },
		{ PUSH_EQUIPPED_ITEMS_STATE, []() { return std::make_unique<Received<PushEquippedItemsState>>(); } },
		{ POP_EQUIPPED_ITEMS_STATE, []() { return std::make_unique<Received<PopEquippedItemsState>>(); } },
		{ RESYNC_EQUIPMENT, []() { return std::make_unique<Received<ResyncEquipment>>(); } },
		{ CLIENT_ITEM_CONSUMED, []() { return std::make_unique<Received<ClientItemConsumed>>(); } },
		{ USE_NON_EQUIPMENT_ITEM, []() { return std::make_unique<Received<UseNonEquipmentItem>>(); } },
		{ SET_CONSUMABLE_ITEM, []() { return std::make_unique<Received<SetConsumableItem>>(); } },
		{ UPDATE_INVENTORY_GROUP, []() { return std::make_unique<Received<UpdateInventoryGroup>>(); } },
		{ UPDATE_INVENTORY_GROUP_CONTENTS, []() { return std::make_unique<Received<UpdateInventoryGroupContents>>(); } },

		// Pets
		{ PET_TAMING_TRY_BUILD, []() { return std::make_unique<Received<PetTamingTryBuild>>(); } },
		{ NOTIFY_TAMING_BUILD_SUCCESS, []() { return std::make_unique<Received<NotifyTamingBuildSuccess>>(); } },
		{ REQUEST_SET_PET_NAME, []() { return std::make_unique<Received<RequestSetPetName>>(); } },
		{ START_SERVER_PET_MINIGAME_TIMER, []() { return std::make_unique<Received<StartServerPetMinigameTimer>>(); } },
		{ CLIENT_EXIT_TAMING_MINIGAME, []() { return std::make_unique<Received<ClientExitTamingMinigame>>(); } },
		{ COMMAND_PET, []() { return std::make_unique<Received<CommandPet>>(); } },
		{ DESPAWN_PET, []() { return std::make_unique<Received<DespawnPet>>(); } },

		// Property
		{ SET_PROPERTY_ACCESS, []() { return std::make_unique<Received<SetPropertyAccess>>(); } },
		{ UPDATE_PROPERTY_OR_MODEL_FOR_FILTER_CHECK, []() { return std::make_unique<Received<UpdatePropertyOrModelForFilterCheck>>(); } },
		{ QUERY_PROPERTY_DATA, []() { return std::make_unique<Received<QueryPropertyData>>(); } },
		{ PROPERTY_EDITOR_BEGIN, []() { return std::make_unique<Received<PropertyEditorBegin>>(); } },
		{ PROPERTY_EDITOR_END, []() { return std::make_unique<Received<PropertyEditorEnd>>(); } },
		{ PROPERTY_CONTENTS_FROM_CLIENT, []() { return std::make_unique<Received<PropertyContentsFromClient>>(); } },
		{ PROPERTY_MODERATION_ACTION, []() { return std::make_unique<Received<PropertyModerationAction>>(); } },
		{ REQUEST_LEAVE_PROPERTY, []() { return std::make_unique<Received<RequestLeaveProperty>>(); } },
		{ ZONE_PROPERTY_MODEL_EQUIPPED, []() { return std::make_unique<Received<ZonePropertyModelEquipped>>(); } },
		{ ZONE_PROPERTY_MODEL_ROTATED, []() { return std::make_unique<Received<ZonePropertyModelRotated>>(); } },
		{ PLACE_PROPERTY_MODEL, []() { return std::make_unique<Received<PlacePropertyModel>>(); } },
		{ CREATE_MODEL_FROM_CLIENT, []() { return std::make_unique<Received<UpdateModelFromClient>>(); } },
		{ DELETE_MODEL_FROM_CLIENT, []() { return std::make_unique<Received<DeleteModelFromClient>>(); } },
		{ CONTROL_BEHAVIORS, []() { return std::make_unique<Received<GameMessages::ControlBehaviors>>(); } },
		{ PROPERTY_ENTRANCE_SYNC, []() { return std::make_unique<Received<PropertyEntranceSync>>(); } },
		{ ENTER_PROPERTY1, []() { return std::make_unique<Received<EnterProperty1>>(); } },
		{ UPDATE_PROPERTY_PERFORMANCE_COST, []() { return std::make_unique<Received<UpdatePropertyPerformanceCost>>(); } },
		{ REPORT_OFFENSIVE_MODEL, []() { return std::make_unique<Received<ReportOffensiveModel>>(); } },
		{ REPORT_OFFENSIVE_PROPERTY, []() { return std::make_unique<Received<ReportOffensiveProperty>>(); } },
		{ GET_HOT_PROPERTY_DATA, []() { return std::make_unique<Received<GetHotPropertyData>>(); } },

		// Building
		{ START_BUILDING_WITH_ITEM, []() { return std::make_unique<Received<StartBuildingWithItem>>(); } },
		{ DONE_ARRANGING_WITH_ITEM, []() { return std::make_unique<Received<DoneArrangingWithItem>>(); } },
		{ MODULAR_BUILD_FINISH, []() { return std::make_unique<Received<ModularBuildFinish>>(); } },
		{ MODULAR_BUILD_MOVE_AND_EQUIP, []() { return std::make_unique<Received<ModularBuildMoveAndEquip>>(); } },
		{ MODULAR_BUILD_CONVERT_MODEL, []() { return std::make_unique<Received<ModularBuildConvertModel>>(); } },
		{ SET_BUILD_MODE, []() { return std::make_unique<Received<SetBuildMode>>(); } },
		{ BUILD_MODE_SET, []() { return std::make_unique<Received<BuildModeSet>>(); } },
		{ BUILD_EXIT_CONFIRMATION, []() { return std::make_unique<Received<BuildExitConfirmation>>(); } },
		{ UN_USE_BBB_MODEL, []() { return std::make_unique<Received<UnUseBBBModel>>(); } },
		{ FETCH_MODEL_METADATA_REQUEST, []() { return std::make_unique<Received<FetchModelMetadataRequest>>(); } },
		{ BBB_LOAD_ITEM_REQUEST, []() { return std::make_unique<Received<BBBLoadItemRequest>>(); } },
		{ BBB_SAVE_REQUEST, []() { return std::make_unique<Received<BBBSaveRequest>>(); } },
		{ SET_BBB_AUTOSAVE, []() { return std::make_unique<Received<SetBBBAutosave>>(); } },
		{ ACTIVATE_BRICK_MODE, []() { return std::make_unique<Received<ActivateBrickMode>>(); } },
		{ MOVE_INVENTORY_BATCH, []() { return std::make_unique<Received<MoveInventoryBatch>>(); } },

		// Vendors and donation vendors
		{ REQUEST_VENDOR_STATUS_UPDATE, []() { return std::make_unique<Received<RequestVendorStatusUpdate>>(); } },
		{ BUY_FROM_VENDOR, []() { return std::make_unique<Received<BuyFromVendor>>(); } },
		{ SELL_TO_VENDOR, []() { return std::make_unique<Received<SellToVendor>>(); } },
		{ BUYBACK_FROM_VENDOR, []() { return std::make_unique<Received<BuybackFromVendor>>(); } },
		{ ADD_DONATION_ITEM, []() { return std::make_unique<Received<AddDonationItem>>(); } },
		{ REMOVE_DONATION_ITEM, []() { return std::make_unique<Received<RemoveDonationItem>>(); } },
		{ CONFIRM_DONATION_ON_PLAYER, []() { return std::make_unique<Received<ConfirmDonationOnPlayer>>(); } },
		{ CANCEL_DONATION_ON_PLAYER, []() { return std::make_unique<Received<CancelDonationOnPlayer>>(); } },

		// Trading
		{ CLIENT_TRADE_REQUEST, []() { return std::make_unique<Received<ClientTradeRequest>>(); } },
		{ CLIENT_TRADE_CANCEL, []() { return std::make_unique<Received<ClientTradeCancel>>(); } },
		{ CLIENT_TRADE_ACCEPT, []() { return std::make_unique<Received<ClientTradeAccept>>(); } },
		{ CLIENT_TRADE_UPDATE, []() { return std::make_unique<Received<ClientTradeUpdate>>(); } },

		// Skills
		{ SELECT_SKILL, []() { return std::make_unique<Received<SelectSkill>>(); } },
		{ START_SKILL, []() { return std::make_unique<Received<StartSkill>>(); } },
		{ SYNC_SKILL, []() { return std::make_unique<Received<SyncSkill>>(); } },
		{ CASTER_DEAD, []() { return std::make_unique<Received<CasterDead>>(); } },
		{ REQUEST_SERVER_PROJECTILE_IMPACT, []() { return std::make_unique<Received<RequestServerProjectileImpact>>(); } },

		// Combat
		{ REQUEST_DIE, []() { return std::make_unique<Received<RequestDie>>(); } },
		{ REQUEST_SMASH_PLAYER, []() { return std::make_unique<Received<RequestSmashPlayer>>(); } },
		{ REQUEST_RESURRECT, []() { return std::make_unique<Received<RequestResurrect>>(); } },
		{ RESURRECT, []() { return std::make_unique<Received<Resurrect>>(); } },
		{ ACTIVATE_BUBBLE_BUFF, []() { return std::make_unique<Received<ActivateBubbleBuff>>(); } },
		{ DECTIVATE_BUBBLE_BUFF, []() { return std::make_unique<Received<DeactivateBubbleBuff>>(); } },
		// Zone lifecycle
		{ PLAYER_LOADED, []() { return std::make_unique<Received<PlayerLoaded>>(); } },
		{ READY_FOR_UPDATES, []() { return std::make_unique<ReadyForUpdates>(); } },
		{ NOTIFY_SERVER_LEVEL_PROCESSING_COMPLETE, []() { return std::make_unique<Received<NotifyServerLevelProcessingComplete>>(); } },
		{ ZONE_SUMMARY_DISMISSED, []() { return std::make_unique<Received<ZoneSummaryDismissed>>(); } },
		{ MISSION_DIALOGUE_CANCELLED, []() { return std::make_unique<Received<MissionDialogueCancelled>>(); } },

		// Objects and scripts
		{ FIRE_EVENT_SERVER_SIDE, []() { return std::make_unique<Received<FireEventServerSide>>(); } },

		// Player state, chat commands, reports
		{ PARSE_CHAT_MESSAGE, []() { return std::make_unique<Received<ParseChatMessage>>(); } },
		{ PICKUP_CURRENCY, []() { return std::make_unique<Received<PickupCurrency>>(); } },
		{ MODIFY_PLAYER_ZONE_STATISTIC, []() { return std::make_unique<Received<ModifyPlayerZoneStatistic>>(); } },
		{ UPDATE_PLAYER_STATISTIC, []() { return std::make_unique<Received<UpdatePlayerStatistic>>(); } },
		{ SET_TOOLTIP_FLAG, []() { return std::make_unique<Received<SetTooltipFlag>>(); } },
		{ SET_LAST_CUSTOM_BUILD, []() { return std::make_unique<Received<SetLastCustomBuild>>(); } },
		{ REPORT_BUG, []() { return std::make_unique<Received<ReportBug>>(); } },
		{ VERIFY_ACK, []() { return std::make_unique<Received<VerifyAck>>(); } },

		// Quickbuilds
		{ REBUILD_CANCEL, []() { return std::make_unique<Received<RebuildCancel>>(); } },

		// Activities, matches, leaderboards, shooting galleries
		{ MATCH_REQUEST, []() { return std::make_unique<Received<MatchRequest>>(); } },
		{ REQUEST_ACTIVITY_SUMMARY_LEADERBOARD_DATA, []() { return std::make_unique<Received<RequestActivitySummaryLeaderboardData>>(); } },
		{ SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA, []() { return std::make_unique<Received<SendActivitySummaryLeaderboardData>>(); } },
		{ ACTIVITY_STATE_CHANGE_REQUEST, []() { return std::make_unique<Received<ActivityStateChangeRequest>>(); } },
		{ UPDATE_SHOOTING_GALLERY_ROTATION, []() { return std::make_unique<Received<UpdateShootingGalleryRotation>>(); } },

		// Movement: platforms, rails, mounts, ghosting
		{ REQUEST_PLATFORM_RESYNC, []() { return std::make_unique<Received<RequestPlatformResync>>(); } },
		{ CLIENT_RAIL_MOVEMENT_READY, []() { return std::make_unique<Received<ClientRailMovementReady>>(); } },
		{ CANCEL_RAIL_MOVEMENT, []() { return std::make_unique<Received<CancelRailMovement>>(); } },
		{ PLAYER_RAIL_ARRIVED_NOTIFICATION, []() { return std::make_unique<Received<PlayerRailArrivedNotification>>(); } },
		{ REQUEST_RAIL_ACTIVATOR_STATE, []() { return std::make_unique<Received<RequestRailActivatorState>>(); } },
		{ DISMOUNT_COMPLETE, []() { return std::make_unique<Received<DismountComplete>>(); } },
		{ ACKNOWLEDGE_POSSESSION, []() { return std::make_unique<Received<AcknowledgePossession>>(); } },
		{ TOGGLE_GHOST_REFERENCE_OVERRIDE, []() { return std::make_unique<Received<ToggleGhostReferenceOverride>>(); } },
		{ SET_GHOST_REFERENCE_POSITION, []() { return std::make_unique<Received<SetGhostReferencePosition>>(); } },
		{ MODIFY_GHOSTING_DISTANCE, []() { return std::make_unique<Received<ModifyGhostingDistance>>(); } },
	};

	// Messages a client only sends for its own player (or the vehicle or mount that player possesses). Messages a
	// client sends to world objects (vendors, build areas, the property, pets, activities, ...) are not here; neither
	// are ReadyForUpdates (sent for every object the client loaded) and RequestServerObjectInfo (names its target in
	// a field).
	const std::set<MessageType::Game> g_OwnPlayerMessages = {
		// Inventory
		EQUIP_INVENTORY, UN_EQUIP_INVENTORY, REMOVE_ITEM_FROM_INVENTORY, MOVE_ITEM_IN_INVENTORY,
		MOVE_ITEM_BETWEEN_INVENTORY_TYPES, REQUEST_MOVE_ITEM_BETWEEN_INVENTORY_TYPES, MOVE_INVENTORY_BATCH,
		PUSH_EQUIPPED_ITEMS_STATE, POP_EQUIPPED_ITEMS_STATE, RESYNC_EQUIPMENT, CLIENT_ITEM_CONSUMED, USE_NON_EQUIPMENT_ITEM,
		SET_CONSUMABLE_ITEM, UPDATE_INVENTORY_GROUP, UPDATE_INVENTORY_GROUP_CONTENTS, PICKUP_ITEM, PICKUP_CURRENCY,

		// Character, flags, statistics, loading, ghosting
		SET_FLAG, SET_TOOLTIP_FLAG, SET_LAST_CUSTOM_BUILD, MODIFY_PLAYER_ZONE_STATISTIC, UPDATE_PLAYER_STATISTIC,
		CELEBRATION_COMPLETED, SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA, PARSE_CHAT_MESSAGE, REPORT_BUG, GET_HOT_PROPERTY_DATA,
		PLAYER_LOADED, NOTIFY_SERVER_LEVEL_PROCESSING_COMPLETE, VERIFY_ACK, MODIFY_GHOSTING_DISTANCE,
		TOGGLE_GHOST_REFERENCE_OVERRIDE, SET_GHOST_REFERENCE_POSITION,

		// Use, missions, matches
		REQUEST_USE, RESPOND_TO_MISSION, SET_MISSION_TYPE_STATE, SET_MISSION_VIEWED, MATCH_REQUEST,

		// Possession
		ACKNOWLEDGE_POSSESSION, DISMOUNT_COMPLETE,

		// Skills, death
		SELECT_SKILL, START_SKILL, SYNC_SKILL, REQUEST_SERVER_PROJECTILE_IMPACT, REQUEST_DIE, REQUEST_SMASH_PLAYER,
		REQUEST_RESURRECT, RESURRECT, ACTIVATE_BUBBLE_BUFF, DECTIVATE_BUBBLE_BUFF,

		// Property editor
		PROPERTY_EDITOR_BEGIN, PROPERTY_EDITOR_END, PROPERTY_CONTENTS_FROM_CLIENT, PLACE_PROPERTY_MODEL,
		CREATE_MODEL_FROM_CLIENT, DELETE_MODEL_FROM_CLIENT,

		// Building
		BUILD_MODE_SET, BUILD_EXIT_CONFIRMATION, FETCH_MODEL_METADATA_REQUEST, BBB_LOAD_ITEM_REQUEST, BBB_SAVE_REQUEST,
		SET_BBB_AUTOSAVE, ACTIVATE_BRICK_MODE,

		// Pet taming
		PET_TAMING_TRY_BUILD, NOTIFY_TAMING_BUILD_SUCCESS, REQUEST_SET_PET_NAME, START_SERVER_PET_MINIGAME_TIMER,
		CLIENT_EXIT_TAMING_MINIGAME, DESPAWN_PET,

		// Donations, trades
		CONFIRM_DONATION_ON_PLAYER, CANCEL_DONATION_ON_PLAYER, CLIENT_TRADE_REQUEST, CLIENT_TRADE_CANCEL,
		CLIENT_TRADE_ACCEPT, CLIENT_TRADE_UPDATE,

		// Rails
		CLIENT_RAIL_MOVEMENT_READY, CANCEL_RAIL_MOVEMENT,
	};

	struct IgnoredNotes {
		std::chrono::steady_clock::time_point last;
		uint32_t heldBack{};
	};
	std::map<SystemAddress, IgnoredNotes> g_IgnoredNotes;
};

Entity* GameMessageHandler::GetClientTarget(const LWOOBJID objectID, const MessageType::Game messageID, Entity* const player) {
	auto* const entity = Game::entityManager->GetEntity(objectID);
	// BuildExitConfirmation is addressed to the thinking hat the player wears, or to no object: an item is not an
	// entity here, so the player who sent it takes it
	if (!entity && messageID == MessageType::Game::BUILD_EXIT_CONFIRMATION) return player;
	return entity;
}

bool GameMessageHandler::IsForOwnPlayer(const MessageType::Game messageID) {
	return g_OwnPlayerMessages.contains(messageID);
}

bool GameMessageHandler::SenderMayTarget(const MessageType::Game messageID, const Entity* const player, const Entity& target) {
	// A client may only send these for its own player or what it controls
	return !IsForOwnPlayer(messageID) || GameMessages::SenderPlaysOrPossesses(player, &target);
}

bool GameMessageHandler::IgnoredNoteDue(const SystemAddress& sysAddr, const std::chrono::steady_clock::time_point now, uint32_t& heldBack) {
	// Addresses come and go: start over rather than keep every address ever seen
	if (g_IgnoredNotes.size() > 4096 && !g_IgnoredNotes.contains(sysAddr)) g_IgnoredNotes.clear();
	const auto [it, first] = g_IgnoredNotes.try_emplace(sysAddr);
	auto& notes = it->second;
	if (!first && now - notes.last < kIgnoredNoteInterval) {
		++notes.heldBack;
		return false;
	}
	heldBack = notes.heldBack;
	notes.last = now;
	notes.heldBack = 0;
	return true;
}

void GameMessageHandler::HandleMessage(RakNet::BitStream& inStream, const SystemAddress& sysAddr, LWOOBJID objectID, MessageType::Game messageID) {
	// The dashboard's message inspector (sees every message a client sends; nothing to do unless a capture runs)
	if (MessageInspector::IsCapturing()) MessageInspector::RecordReceived(sysAddr, objectID, messageID, inStream);

	User* usr = UserManager::Instance()->GetUser(sysAddr);

	if (!usr) {
		LOG("Failed to find a logged in user for (%llu), aborting GM: %4i, %s!", objectID, messageID, StringifiedEnum::ToString(messageID).data());
		return;
	}

	auto* const player = Game::entityManager->GetEntity(usr->GetLoggedInChar());
	Entity* entity = GetClientTarget(objectID, messageID, player);

	if (!entity) {
		LOG("Failed to find associated entity (%llu), aborting GM: %4i, %s!", objectID, messageID, StringifiedEnum::ToString(messageID).data());
		return;
	}

	if (messageID != MessageType::Game::READY_FOR_UPDATES) LOG_DEBUG("Received GM with ID and name: %4i, %s", messageID, StringifiedEnum::ToString(messageID).data());

	auto handler = g_MessageHandlers.find(messageID);
	if (handler != g_MessageHandlers.end()) {
		auto msg = handler->second();

		if (!SenderMayTarget(messageID, player, *entity)) {
			uint32_t heldBack = 0;
			if (IgnoredNoteDue(sysAddr, std::chrono::steady_clock::now(), heldBack)) {
				LOG("Ignored GM %4i, %s from (%llu) for (%llu) LOT %i: only sent for the sender's own player (%u more from this address since the last note)",
					messageID, StringifiedEnum::ToString(messageID).data(), usr->GetLoggedInChar(), entity->GetObjectID(), entity->GetLOT(), heldBack);
			}
			return;
		}

		// Verify that the system address user is able to use this message.
		if (msg->requiredGmLevel > eGameMasterLevel::CIVILIAN) {
			auto* usingEntity = Game::entityManager->GetEntity(usr->GetLoggedInChar());
			if (!usingEntity || usingEntity->GetGMLevel() < msg->requiredGmLevel) {
				if (usingEntity) LOG("User %s (%llu) does not have the required GM level to execute this command.", usingEntity->GetCharacter()->GetName().c_str(), usingEntity->GetObjectID());
				else LOG("ObjectID %llu tried to use a gm required message.", usr->GetLoggedInChar());
				return;
			}
		}

		msg->target = objectID;
		if (!msg->Deserialize(inStream)) {
			LOG("Dropping malformed GM %4i, %s from (%llu) targeting (%llu)", messageID, StringifiedEnum::ToString(messageID).data(), usr->GetLoggedInChar(), objectID);
			return;
		}
		msg->Handle(*entity, sysAddr);
		return;
	}

	// The Happy Flower editor's messages, logged always until the server handles them (what a client sends while editing)
	const bool isHappyFlower = messageID >= MessageType::Game::HF_ATTRIBUTES_PUSH && messageID <= MessageType::Game::HF_GETS_WANT_PATH;
	if (isHappyFlower) LOG("Received unhandled Happy Flower GM: %4i, %s", messageID, StringifiedEnum::ToString(messageID).data());
	else LOG_DEBUG("Received Unknown GM with ID: %4i, %s", messageID, StringifiedEnum::ToString(messageID).data());
}

std::unique_ptr<GameMessages::NetGameMsg> GameMessageHandler::CreateReceived(MessageType::Game messageID) {
	const auto handler = g_MessageHandlers.find(messageID);
	return handler == g_MessageHandlers.end() ? nullptr : handler->second();
}
