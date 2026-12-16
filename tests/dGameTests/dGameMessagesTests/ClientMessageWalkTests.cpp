#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "GameMessageTestUtils.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "FactionTriggerComponent.h"
#include "FlagComponent.h"
#include "GameMessageHandler.h"
#include "InventoryComponent.h"
#include "MissionComponent.h"
#include "PetControlComponent.h"
#include "PlayerPetTamingComponent.h"
#include "PropertyEditorComponent.h"
#include "TradeComponent.h"
#include "LevelProgressionComponent.h"
#include "PossessorComponent.h"
#include "TriggerComponent.h"
#include "GateRushComponent.h"
#include "MessageType/Game.h"

using enum MessageType::Game;

namespace {
	// The messages a client may send: the only IDs the network path deserializes. Adding one should be deliberate,
	// so it is written out here as well as in the dispatcher's table; the two must stay equal.
	const std::set<MessageType::Game> kClientSendable = {
		REQUEST_USE, REQUEST_SERVER_OBJECT_INFO, SHOOTING_GALLERY_FIRE, PICKUP_ITEM,
		REQUEST_ACTIVITY_EXIT, MODULE_ASSEMBLY_QUERY_DATA, VEHICLE_SET_WHEEL_LOCK_STATE, MODULAR_ASSEMBLY_NIF_COMPLETED,
		RACING_CLIENT_READY, NOTIFY_SERVER_VEHICLE_ADD_PASSIVE_BOOST_ACTION, NOTIFY_SERVER_VEHICLE_REMOVE_PASSIVE_BOOST_ACTION, RACING_PLAYER_INFO_RESET_FINISHED,
		VEHICLE_NOTIFY_HIT_IMAGINATION_SERVER, VEHICLE_NOTIFY_HIT_WEAPON_POWERUP_SERVER, RESPOND_TO_MISSION, MISSION_DIALOGUE_OK, REQUEST_LINKED_MISSION,
		SET_FLAG, HAS_BEEN_COLLECTED, SET_MISSION_TYPE_STATE, SET_MISSION_VIEWED,
		PLAY_EMOTE, MESSAGE_BOX_RESPOND, CELEBRATION_COMPLETED, CHOICE_BOX_RESPOND,
		CINEMATIC_UPDATE, EQUIP_INVENTORY, UN_EQUIP_INVENTORY, REMOVE_ITEM_FROM_INVENTORY,
		MOVE_ITEM_IN_INVENTORY, MOVE_ITEM_BETWEEN_INVENTORY_TYPES, REQUEST_MOVE_ITEM_BETWEEN_INVENTORY_TYPES, PUSH_EQUIPPED_ITEMS_STATE,
		POP_EQUIPPED_ITEMS_STATE, RESYNC_EQUIPMENT, CLIENT_ITEM_CONSUMED, USE_NON_EQUIPMENT_ITEM,
		SET_CONSUMABLE_ITEM, UPDATE_INVENTORY_GROUP, UPDATE_INVENTORY_GROUP_CONTENTS, PET_TAMING_TRY_BUILD,
		NOTIFY_TAMING_BUILD_SUCCESS, REQUEST_SET_PET_NAME, START_SERVER_PET_MINIGAME_TIMER, CLIENT_EXIT_TAMING_MINIGAME,
		COMMAND_PET, NOTIFY_PET, DESPAWN_PET, SET_PROPERTY_ACCESS, UPDATE_PROPERTY_OR_MODEL_FOR_FILTER_CHECK,
		QUERY_PROPERTY_DATA, PROPERTY_EDITOR_BEGIN, PROPERTY_EDITOR_END, PROPERTY_CONTENTS_FROM_CLIENT,
		PROPERTY_MODERATION_ACTION, REQUEST_LEAVE_PROPERTY, RENEW_PROPERTY, ZONE_PROPERTY_MODEL_EQUIPPED, ZONE_PROPERTY_MODEL_ROTATED,
		PLACE_PROPERTY_MODEL, CREATE_MODEL_FROM_CLIENT, DELETE_MODEL_FROM_CLIENT, CONTROL_BEHAVIORS,
		PROPERTY_ENTRANCE_SYNC, ENTER_PROPERTY1, UPDATE_PROPERTY_PERFORMANCE_COST, REPORT_OFFENSIVE_MODEL,
		REPORT_OFFENSIVE_PROPERTY, GET_HOT_PROPERTY_DATA, START_BUILDING_WITH_ITEM, DONE_ARRANGING_WITH_ITEM,
		MODULAR_BUILD_FINISH, MODULAR_BUILD_MOVE_AND_EQUIP, MODULAR_BUILD_CONVERT_MODEL, SET_BUILD_MODE,
		BUILD_MODE_SET, BUILD_EXIT_CONFIRMATION, UN_USE_BBB_MODEL, FETCH_MODEL_METADATA_REQUEST,
		BBB_LOAD_ITEM_REQUEST, BBB_SAVE_REQUEST, SET_BBB_AUTOSAVE, ACTIVATE_BRICK_MODE,
		MOVE_INVENTORY_BATCH, REQUEST_VENDOR_STATUS_UPDATE, BUY_FROM_VENDOR, SELL_TO_VENDOR,
		BUYBACK_FROM_VENDOR, ADD_DONATION_ITEM, REMOVE_DONATION_ITEM, CONFIRM_DONATION_ON_PLAYER,
		CANCEL_DONATION_ON_PLAYER, CLIENT_TRADE_REQUEST, CLIENT_TRADE_CANCEL, CLIENT_TRADE_ACCEPT,
		CLIENT_TRADE_UPDATE, SELECT_SKILL, START_SKILL, SYNC_SKILL,
		CASTER_DEAD, REQUEST_SERVER_PROJECTILE_IMPACT, REQUEST_DIE, REQUEST_SMASH_PLAYER,
		REQUEST_RESURRECT, RESURRECT, ACTIVATE_BUBBLE_BUFF, DECTIVATE_BUBBLE_BUFF,
		PLAYER_LOADED, READY_FOR_UPDATES, NOTIFY_SERVER_LEVEL_PROCESSING_COMPLETE, ZONE_SUMMARY_DISMISSED,
		MISSION_DIALOGUE_CANCELLED, FIRE_EVENT_SERVER_SIDE, PARSE_CHAT_MESSAGE, PICKUP_CURRENCY,
		MODIFY_PLAYER_ZONE_STATISTIC, UPDATE_PLAYER_STATISTIC, SET_TOOLTIP_FLAG, SET_LAST_CUSTOM_BUILD,
		REPORT_BUG, VERIFY_ACK, REBUILD_CANCEL, MATCH_REQUEST,
		REQUEST_ACTIVITY_SUMMARY_LEADERBOARD_DATA, SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA, ACTIVITY_STATE_CHANGE_REQUEST, UPDATE_SHOOTING_GALLERY_ROTATION,
		UPDATE_PROJECTILE_LAUNCHER_ROTATION,
		REQUEST_PLATFORM_RESYNC, CLIENT_RAIL_MOVEMENT_READY, CANCEL_RAIL_MOVEMENT, PLAYER_RAIL_ARRIVED_NOTIFICATION,
		REQUEST_RAIL_ACTIVATOR_STATE, DISMOUNT_COMPLETE, ACKNOWLEDGE_POSSESSION, TOGGLE_GHOST_REFERENCE_OVERRIDE,
		SET_GHOST_REFERENCE_POSITION, MODIFY_GHOSTING_DISTANCE, GATE_RUSH_VEHICLE_HIT_GATE,
		CHOICE_BUILD_SELECTION_CONFIRMED, JET_PACK_FLYING,
	};

	// Client messages the server reads and deliberately does nothing with: no component registers a handler, so
	// they are taken (deserialized, checked) and dropped.
	const std::set<MessageType::Game> kDeliberatelyDropped = {
		MODIFY_GHOSTING_DISTANCE,
		JET_PACK_FLYING, // the jetpack flight state: nothing on the server uses it
	};

	constexpr uint32_t kIdRange = 1u << 16;
}

// The network path reads exactly the whitelist: every ID of the enum's range outside it is not deserialized, and
// none of the server-internal messages is in it.
TEST(ClientMessageWhitelistTest, OnlyTheWhitelistIsRead) {
	uint32_t read = 0, rejected = 0;
	for (uint32_t raw = 0; raw < kIdRange; ++raw) {
		const auto id = static_cast<MessageType::Game>(raw);
		const auto message = GameMessageHandler::CreateReceived(id);
		if (kClientSendable.contains(id)) {
			ASSERT_NE(message, nullptr) << raw;
			EXPECT_EQ(message->msgId, id) << raw;
			++read;
		} else {
			EXPECT_EQ(message, nullptr) << raw << " " << magic_enum::enum_name(id);
			++rejected;
		}
	}
	EXPECT_EQ(read, kClientSendable.size());
	EXPECT_EQ(read + rejected, kIdRange);
	RecordProperty("read", read);
	RecordProperty("rejected", rejected);

	// Every message the server only sends to itself or to a client, by name
	for (const auto id : { SET_FACTION, REMOVE_TEAM_BUFFS, RESET_MODEL_TO_DEFAULTS, CONFIGURE_RACING_CONTROL, GET_POSITION,
		GET_FLAG, GET_MISSION_STATE, MISSION_NEEDS_LOT, IS_DEAD, GET_GM_INVIS, TOGGLE_GM_INVIS, ZONE_LOADED_INFO, OBJECT_LOADED,
		CHILD_LOADED, CHILD_REMOVED, ACTIVITY_NOTIFY, NOTIFY_COMBAT_AI_STATE_CHANGE, GET_OBJECT_REPORT_INFO, DROP_CLIENT_LOOT,
		GET_FACTION_TOKEN_TYPE, CHECK_TRIGGERS_AND_FIRE_IF_NEEDED, GET_ANGULAR_VELOCITY, SET_ANGULAR_VELOCITY,
		PLAYER_RESURRECTION_FINISHED, TIMER_DONE, PROXIMITY_UPDATE, COLLISION_PHANTOM, DIE, ON_HIT, CHOICEBUILD_COMPLETE }) {
		EXPECT_FALSE(kClientSendable.contains(id)) << magic_enum::enum_name(id);
		EXPECT_EQ(GameMessageHandler::CreateReceived(id), nullptr) << magic_enum::enum_name(id);
	}
	for (const auto id : kDeliberatelyDropped) EXPECT_TRUE(kClientSendable.contains(id)) << magic_enum::enum_name(id);
}

// The dispatcher gives no way around the table: a message it does not list is neither read nor handled, whatever
// components register for it.
class ClientMessageWalkTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		std::string path;
		if (const char* env = std::getenv("DLU_CDSERVER_SQLITE")) path = env;
		else path = std::string(PROJECT_SOURCE_DIR) + "/build/resServer/CDServer.sqlite";
		if (!std::filesystem::exists(path)) GTEST_SKIP() << "No CDServer.sqlite at " << path;
		SetUpDependencies();
		setUp = true;
		CDClientDatabase::Connect(path);
		CDClientDatabase::ExecuteDML("PRAGMA query_only = ON;");
		CDClientManager::LoadValuesFromDatabase();
	}

	// A skipped test set nothing up, so it has nothing to tear down (the last test's pointers are gone)
	void TearDown() override { if (setUp) TearDownDependencies(); }

	bool setUp = false;
};

// Every message a client may send reaches a handler: some object of the real object table (or the player) registers
// one for it, or it is on the deliberately dropped list.
TEST_F(ClientMessageWalkTest, EveryClientMessageReachesAHandlerOrIsDropped) {
	std::set<MessageType::Game> handled;
	const auto collect = [&](const Entity& entity) {
		for (const auto id : kClientSendable) {
			if (entity.HasMsgHandler(id)) handled.insert(id);
		}
	};

	// The player: the registry's player object, with the components a player with a user gets
	{
		info.lot = 1;
		Entity player(0x1000000000000001LL, info);
		Character character(1, nullptr);
		player.Initialize();
		player.SetCharacter(&character);
		player.AddComponent<CharacterComponent>(-1, &character, GameMessageTestUtils::ClientAddress());
		player.AddComponent<MissionComponent>(-1);
		player.AddComponent<FlagComponent>(-1);
		player.AddComponent<FactionTriggerComponent>(-1);
		player.AddComponent<PlayerPetTamingComponent>(-1);
		player.AddComponent<PropertyEditorComponent>(-1);
		player.AddComponent<PetControlComponent>(-1);
		player.AddComponent<TradeComponent>(-1);
		player.AddComponent<LevelProgressionComponent>(-1);
		player.AddComponent<PossessorComponent>(-1);
		collect(player);

		// An object with a trigger (the level's trigger_id)
		info.lot = 2;
		Entity triggered(0x1000000000000002LL, info);
		triggered.AddComponent<TriggerComponent>(-1, std::string("0:0"));
		collect(triggered);
		info.lot = 1;
		player.SetCharacter(nullptr);
	}

	// A gate rush (the zone control of the test zones 312 and 314, LOTs 13905 and 14588, which not every client's
	// database has an Objects row for)
	{
		info.lot = 14588;
		Entity gateRush(0x1000000000000003LL, info);
		gateRush.AddComponent<GateRushComponent>(57);
		collect(gateRush);
		info.lot = 1;
	}

	// Every object of the table, one for each distinct set of components (a scripted object by its LOT: the script
	// registers its own messages)
	std::vector<int32_t> lots;
	auto query = CDClientDatabase::ExecuteQuery("SELECT id FROM Objects ORDER BY id;");
	while (!query.eof()) {
		lots.push_back(query.getIntField(0));
		query.nextRow();
	}
	std::set<std::vector<int32_t>> seen;
	LWOOBJID id = 288300744895990000;
	uint32_t objects = 0;
	for (const auto lot : lots) {
		if (lot == 1) continue;
		info.lot = lot;
		Entity entity(id++, info);
		entity.Initialize();
		std::vector<int32_t> key;
		for (const auto& [type, component] : entity.GetComponents()) key.push_back(static_cast<int32_t>(type));
		std::ranges::sort(key);
		if (entity.HasComponent(eReplicaComponentType::SCRIPT)) key.push_back(-lot);
		if (!seen.insert(key).second) continue;
		++objects;
		collect(entity);
	}

	uint32_t dropped = 0;
	std::string missing;
	for (const auto message : kClientSendable) {
		if (handled.contains(message)) continue;
		if (kDeliberatelyDropped.contains(message)) {
			++dropped;
			continue;
		}
		missing += std::string(magic_enum::enum_name(message)) + " ";
	}
	EXPECT_TRUE(missing.empty()) << "No object registers a handler for: " << missing;
	for (const auto message : kDeliberatelyDropped) EXPECT_FALSE(handled.contains(message)) << "now handled, take it off the dropped list: " << magic_enum::enum_name(message);
	RecordProperty("objects", objects);
	RecordProperty("handled", handled.size());
	RecordProperty("dropped", dropped);
	std::cout << "client messages " << kClientSendable.size() << ": handled " << handled.size() << ", deliberately dropped " << dropped
		<< " (over " << objects << " distinct objects); not read " << (kIdRange - kClientSendable.size()) << " of " << kIdRange << " IDs\n";
}
