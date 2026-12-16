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

	// The whitelist: the IDs a client may send, and the only ones the network path deserializes and dispatches.
	// A server-internal message is never listed, and registering a handler for an ID does not make it reachable.
	const std::map<MessageType::Game, ReceivedEntry> g_MessageHandlers = {
		{ REQUEST_USE, Receive<RequestUse>()},
		{ REQUEST_SERVER_OBJECT_INFO, Receive<RequestServerObjectInfo>() },
		{ SHOOTING_GALLERY_FIRE, Receive<ShootingGalleryFire>() },
		{ PICKUP_ITEM, Receive<PickupItem>() },
		{ REQUEST_ACTIVITY_EXIT, Receive<RequestActivityExit>() },
		{ CHOICE_BUILD_SELECTION_CONFIRMED, Receive<ChoiceBuildSelectionConfirmed>() },

		// Racing
		{ MODULE_ASSEMBLY_QUERY_DATA, Receive<ModuleAssemblyQueryData>() },
		{ VEHICLE_SET_WHEEL_LOCK_STATE, Receive<VehicleSetWheelLockState>() },
		{ MODULAR_ASSEMBLY_NIF_COMPLETED, Receive<ModularAssemblyNIFCompleted>() },
		{ RACING_CLIENT_READY, Receive<RacingClientReady>() },
		{ NOTIFY_SERVER_VEHICLE_ADD_PASSIVE_BOOST_ACTION, Receive<VehicleNotifyServerAddPassiveBoostAction>() },
		{ NOTIFY_SERVER_VEHICLE_REMOVE_PASSIVE_BOOST_ACTION, Receive<VehicleNotifyServerRemovePassiveBoostAction>() },
		{ RACING_PLAYER_INFO_RESET_FINISHED, Receive<RacingPlayerInfoResetFinished>() },
		{ VEHICLE_NOTIFY_HIT_IMAGINATION_SERVER, Receive<VehicleNotifyHitImaginationServer>() },
		{ VEHICLE_NOTIFY_HIT_WEAPON_POWERUP_SERVER, Receive<VehicleNotifyHitWeaponPowerupServer>() },
		{ GATE_RUSH_VEHICLE_HIT_GATE, Receive<GateRushVehicleHitGate>() },

		// Missions, flags, collectibles
		{ RESPOND_TO_MISSION, Receive<RespondToMission>() },
		{ MISSION_DIALOGUE_OK, Receive<MissionDialogueOK>() },
		{ REQUEST_LINKED_MISSION, Receive<RequestLinkedMission>() },
		{ SET_FLAG, Receive<SetFlag>() },
		{ HAS_BEEN_COLLECTED, Receive<HasBeenCollected>() },
		{ SET_MISSION_TYPE_STATE, Receive<SetMissionTypeState>() },
		{ SET_MISSION_VIEWED, Receive<SetMissionViewed>() },

		// Effects, emotes, cinematics, UI
		{ PLAY_EMOTE, Receive<PlayEmote>() },
		{ MESSAGE_BOX_RESPOND, Receive<MessageBoxRespond>() },
		{ CELEBRATION_COMPLETED, Receive<CelebrationCompleted>() },
		{ CHOICE_BOX_RESPOND, Receive<ChoiceBoxRespond>() },
		{ CINEMATIC_UPDATE, Receive<CinematicUpdate>() },

		// Inventory and items
		{ EQUIP_INVENTORY, Receive<EquipInventory>() },
		{ UN_EQUIP_INVENTORY, Receive<UnEquipInventory>() },
		{ REMOVE_ITEM_FROM_INVENTORY, Receive<RemoveItemFromInventory>() },
		{ MOVE_ITEM_IN_INVENTORY, Receive<MoveItemInInventory>() },
		{ MOVE_ITEM_BETWEEN_INVENTORY_TYPES, Receive<MoveItemBetweenInventoryTypes>() },
		{ REQUEST_MOVE_ITEM_BETWEEN_INVENTORY_TYPES, Receive<RequestMoveItemBetweenInventoryTypes>() },
		{ PUSH_EQUIPPED_ITEMS_STATE, Receive<PushEquippedItemsState>() },
		{ POP_EQUIPPED_ITEMS_STATE, Receive<PopEquippedItemsState>() },
		{ RESYNC_EQUIPMENT, Receive<ResyncEquipment>() },
		{ CLIENT_ITEM_CONSUMED, Receive<ClientItemConsumed>() },
		{ USE_NON_EQUIPMENT_ITEM, Receive<UseNonEquipmentItem>() },
		{ SET_CONSUMABLE_ITEM, Receive<SetConsumableItem>() },
		{ UPDATE_INVENTORY_GROUP, Receive<UpdateInventoryGroup>() },
		{ UPDATE_INVENTORY_GROUP_CONTENTS, Receive<UpdateInventoryGroupContents>() },

		// Pets
		{ PET_TAMING_TRY_BUILD, Receive<PetTamingTryBuild>() },
		{ NOTIFY_TAMING_BUILD_SUCCESS, Receive<NotifyTamingBuildSuccess>() },
		{ REQUEST_SET_PET_NAME, Receive<RequestSetPetName>() },
		{ START_SERVER_PET_MINIGAME_TIMER, Receive<StartServerPetMinigameTimer>() },
		{ CLIENT_EXIT_TAMING_MINIGAME, Receive<ClientExitTamingMinigame>() },
		{ COMMAND_PET, Receive<CommandPet>() },
		{ NOTIFY_PET, Receive<NotifyPet>() },
		{ DESPAWN_PET, Receive<DespawnPet>() },

		// Property
		{ SET_PROPERTY_ACCESS, Receive<SetPropertyAccess>() },
		{ UPDATE_PROPERTY_OR_MODEL_FOR_FILTER_CHECK, Receive<UpdatePropertyOrModelForFilterCheck>() },
		{ QUERY_PROPERTY_DATA, Receive<QueryPropertyData>() },
		{ PROPERTY_EDITOR_BEGIN, Receive<PropertyEditorBegin>() },
		{ PROPERTY_EDITOR_END, Receive<PropertyEditorEnd>() },
		{ PROPERTY_CONTENTS_FROM_CLIENT, Receive<PropertyContentsFromClient>() },
		{ PROPERTY_MODERATION_ACTION, Receive<PropertyModerationAction>() },
		{ REQUEST_LEAVE_PROPERTY, Receive<RequestLeaveProperty>() },
		{ RENEW_PROPERTY, Receive<RenewProperty>() },
		{ ZONE_PROPERTY_MODEL_EQUIPPED, Receive<ZonePropertyModelEquipped>() },
		{ ZONE_PROPERTY_MODEL_ROTATED, Receive<ZonePropertyModelRotated>() },
		{ PLACE_PROPERTY_MODEL, Receive<PlacePropertyModel>() },
		{ CREATE_MODEL_FROM_CLIENT, Receive<UpdateModelFromClient>() },
		{ DELETE_MODEL_FROM_CLIENT, Receive<DeleteModelFromClient>() },
		{ CONTROL_BEHAVIORS, Receive<GameMessages::ControlBehaviors>() },
		{ PROPERTY_ENTRANCE_SYNC, Receive<PropertyEntranceSync>() },
		{ ENTER_PROPERTY1, Receive<EnterProperty1>() },
		{ UPDATE_PROPERTY_PERFORMANCE_COST, Receive<UpdatePropertyPerformanceCost>() },
		{ REPORT_OFFENSIVE_MODEL, Receive<ReportOffensiveModel>() },
		{ REPORT_OFFENSIVE_PROPERTY, Receive<ReportOffensiveProperty>() },
		{ GET_HOT_PROPERTY_DATA, Receive<GetHotPropertyData>() },

		// Building
		{ START_BUILDING_WITH_ITEM, Receive<StartBuildingWithItem>() },
		{ DONE_ARRANGING_WITH_ITEM, Receive<DoneArrangingWithItem>() },
		{ MODULAR_BUILD_FINISH, Receive<ModularBuildFinish>() },
		{ MODULAR_BUILD_MOVE_AND_EQUIP, Receive<ModularBuildMoveAndEquip>() },
		{ MODULAR_BUILD_CONVERT_MODEL, Receive<ModularBuildConvertModel>() },
		{ SET_BUILD_MODE, Receive<SetBuildMode>() },
		{ BUILD_MODE_SET, Receive<BuildModeSet>() },
		{ BUILD_EXIT_CONFIRMATION, Receive<BuildExitConfirmation>() },
		{ UN_USE_BBB_MODEL, Receive<UnUseBBBModel>() },
		{ FETCH_MODEL_METADATA_REQUEST, Receive<FetchModelMetadataRequest>() },
		{ BBB_LOAD_ITEM_REQUEST, Receive<BBBLoadItemRequest>() },
		{ BBB_SAVE_REQUEST, Receive<BBBSaveRequest>() },
		{ SET_BBB_AUTOSAVE, Receive<SetBBBAutosave>() },
		{ ACTIVATE_BRICK_MODE, Receive<ActivateBrickMode>() },
		{ MOVE_INVENTORY_BATCH, Receive<MoveInventoryBatch>() },

		// Vendors and donation vendors
		{ REQUEST_VENDOR_STATUS_UPDATE, Receive<RequestVendorStatusUpdate>() },
		{ BUY_FROM_VENDOR, Receive<BuyFromVendor>() },
		{ SELL_TO_VENDOR, Receive<SellToVendor>() },
		{ BUYBACK_FROM_VENDOR, Receive<BuybackFromVendor>() },
		{ ADD_DONATION_ITEM, Receive<AddDonationItem>() },
		{ REMOVE_DONATION_ITEM, Receive<RemoveDonationItem>() },
		{ CONFIRM_DONATION_ON_PLAYER, Receive<ConfirmDonationOnPlayer>() },
		{ CANCEL_DONATION_ON_PLAYER, Receive<CancelDonationOnPlayer>() },

		// Trading
		{ CLIENT_TRADE_REQUEST, Receive<ClientTradeRequest>() },
		{ CLIENT_TRADE_CANCEL, Receive<ClientTradeCancel>() },
		{ CLIENT_TRADE_ACCEPT, Receive<ClientTradeAccept>() },
		{ CLIENT_TRADE_UPDATE, Receive<ClientTradeUpdate>() },

		// Skills
		{ SELECT_SKILL, Receive<SelectSkill>() },
		{ START_SKILL, Receive<StartSkill>() },
		{ SYNC_SKILL, Receive<SyncSkill>() },
		{ CASTER_DEAD, Receive<CasterDead>() },
		{ REQUEST_SERVER_PROJECTILE_IMPACT, Receive<RequestServerProjectileImpact>() },

		// Combat
		{ REQUEST_DIE, Receive<RequestDie>() },
		{ REQUEST_SMASH_PLAYER, Receive<RequestSmashPlayer>() },
		{ REQUEST_RESURRECT, Receive<RequestResurrect>() },
		{ RESURRECT, Receive<Resurrect>() },
		{ ACTIVATE_BUBBLE_BUFF, Receive<ActivateBubbleBuff>() },
		{ DECTIVATE_BUBBLE_BUFF, Receive<DeactivateBubbleBuff>() },
		// Zone lifecycle
		{ PLAYER_LOADED, Receive<PlayerLoaded>() },
		{ READY_FOR_UPDATES, Receive<ReadyForUpdates>() },
		{ NOTIFY_SERVER_LEVEL_PROCESSING_COMPLETE, Receive<NotifyServerLevelProcessingComplete>() },
		{ ZONE_SUMMARY_DISMISSED, Receive<ZoneSummaryDismissed>() },
		{ MISSION_DIALOGUE_CANCELLED, Receive<MissionDialogueCancelled>() },

		// Objects and scripts
		{ FIRE_EVENT_SERVER_SIDE, Receive<FireEventServerSide>() },

		// Player state, chat commands, reports
		{ PARSE_CHAT_MESSAGE, Receive<ParseChatMessage>() },
		{ PICKUP_CURRENCY, Receive<PickupCurrency>() },
		{ MODIFY_PLAYER_ZONE_STATISTIC, Receive<ModifyPlayerZoneStatistic>() },
		{ UPDATE_PLAYER_STATISTIC, Receive<UpdatePlayerStatistic>() },
		{ SET_TOOLTIP_FLAG, Receive<SetTooltipFlag>() },
		{ SET_LAST_CUSTOM_BUILD, Receive<SetLastCustomBuild>() },
		{ REPORT_BUG, Receive<ReportBug>() },
		{ VERIFY_ACK, Receive<VerifyAck>() },

		// Quickbuilds
		{ REBUILD_CANCEL, Receive<RebuildCancel>() },

		// Activities, matches, leaderboards, shooting galleries
		{ MATCH_REQUEST, Receive<MatchRequest>() },
		{ REQUEST_ACTIVITY_SUMMARY_LEADERBOARD_DATA, Receive<RequestActivitySummaryLeaderboardData>() },
		{ SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA, Receive<SendActivitySummaryLeaderboardData>() },
		{ ACTIVITY_STATE_CHANGE_REQUEST, Receive<ActivityStateChangeRequest>() },
		{ UPDATE_SHOOTING_GALLERY_ROTATION, Receive<UpdateShootingGalleryRotation>() },
		{ UPDATE_PROJECTILE_LAUNCHER_ROTATION, Receive<UpdateProjectileLauncherRotation>() },

		// Movement: platforms, rails, mounts, ghosting
		{ REQUEST_PLATFORM_RESYNC, Receive<RequestPlatformResync>() },
		{ JET_PACK_FLYING, Receive<JetPackFlying>() },
		{ CLIENT_RAIL_MOVEMENT_READY, Receive<ClientRailMovementReady>() },
		{ CANCEL_RAIL_MOVEMENT, Receive<CancelRailMovement>() },
		{ PLAYER_RAIL_ARRIVED_NOTIFICATION, Receive<PlayerRailArrivedNotification>() },
		{ REQUEST_RAIL_ACTIVATOR_STATE, Receive<RequestRailActivatorState>() },
		{ DISMOUNT_COMPLETE, Receive<DismountComplete>() },
		{ ACKNOWLEDGE_POSSESSION, Receive<AcknowledgePossession>() },
		{ TOGGLE_GHOST_REFERENCE_OVERRIDE, Receive<ToggleGhostReferenceOverride>() },
		{ SET_GHOST_REFERENCE_POSITION, Receive<SetGhostReferencePosition>() },
		{ MODIFY_GHOSTING_DISTANCE, Receive<ModifyGhostingDistance>() },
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
		auto msg = handler->second.create();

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
		if (messageID == MessageType::Game::REQUEST_USE) {
			const auto& use = static_cast<const GameMessages::RequestUse&>(*msg);
			const auto* const used = Game::entityManager->GetEntity(use.object);
			LOG_DEBUG("RequestUse from (%llu) for (%llu): object (%llu) LOT %i, multi-interact %i id %u type %i, secondary %i",
				usr->GetLoggedInChar(), objectID, use.object, used ? used->GetLOT() : LOT_NULL, use.bIsMultiInteractUse,
				use.multiInteractID, use.multiInteractType, use.secondary);
		}
		DeliverReceived(messageID, *msg, *entity, sysAddr);
		return;
	}

	// The Happy Flower editor's messages, logged always until the server handles them (what a client sends while editing)
	const bool isHappyFlower = messageID >= MessageType::Game::HF_ATTRIBUTES_PUSH && messageID <= MessageType::Game::HF_GETS_WANT_PATH;
	if (isHappyFlower) LOG("Received unhandled Happy Flower GM: %4i, %s", messageID, StringifiedEnum::ToString(messageID).data());
	else LOG_DEBUG("Received Unknown GM with ID: %4i, %s", messageID, StringifiedEnum::ToString(messageID).data());
}

std::unique_ptr<GameMessages::NetGameMsg> GameMessageHandler::CreateReceived(MessageType::Game messageID) {
	const auto handler = g_MessageHandlers.find(messageID);
	return handler == g_MessageHandlers.end() ? nullptr : handler->second.create();
}

void GameMessageHandler::DeliverReceived(const MessageType::Game messageID, GameMessages::NetGameMsg& msg, Entity& entity, const SystemAddress& sysAddr) {
	const auto handler = g_MessageHandlers.find(messageID);
	if (handler != g_MessageHandlers.end() && handler->second.deliver) handler->second.deliver(msg, entity, sysAddr);
}
