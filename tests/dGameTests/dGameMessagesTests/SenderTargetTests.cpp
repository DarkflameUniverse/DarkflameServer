#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessageHandler.h"
#include "PlayerMessages.h"
#include "PossessableComponent.h"

#include "GameMessageTestUtils.h"

using enum MessageType::Game;

// A client sends some messages only for its own player or the object that player possesses; the dispatcher checks
// the target of those before any handler runs.
class SenderTargetTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER_PLAYER = 0x1000000000000002LL;
	static constexpr LWOOBJID VEHICLE = 0x1000000000000010LL;
	static constexpr LWOOBJID OTHER_VEHICLE = 0x1000000000000011LL;
	static constexpr LWOOBJID NPC = 0x1000000000000020LL;
	static constexpr LWOOBJID HAT_ITEM = 0x1000000000000030LL; // an item: not an entity

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> otherPlayer;
	std::unique_ptr<Entity> vehicle;
	std::unique_ptr<Entity> otherVehicle;
	std::unique_ptr<Entity> npc;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		player = std::make_unique<Entity>(PLAYER, info);
		otherPlayer = std::make_unique<Entity>(OTHER_PLAYER, info);
		vehicle = std::make_unique<Entity>(VEHICLE, info);
		vehicle->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
		otherVehicle = std::make_unique<Entity>(OTHER_VEHICLE, info);
		otherVehicle->AddComponent<PossessableComponent>(-1)->SetPossessor(OTHER_PLAYER);
		npc = std::make_unique<Entity>(NPC, info);
		for (auto* const entity : { player.get(), otherPlayer.get(), vehicle.get(), otherVehicle.get(), npc.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { PLAYER, OTHER_PLAYER, VEHICLE, OTHER_VEHICLE, NPC }) Game::entityManager->_removeEntity(id);
		player.reset();
		otherPlayer.reset();
		vehicle.reset();
		otherVehicle.reset();
		npc.reset();
		TearDownDependencies();
	}

	static SystemAddress Address(const uint16_t port) {
		SystemAddress address = GameMessageTestUtils::ClientAddress();
		address.port = port;
		return address;
	}
};

TEST_F(SenderTargetTests, InventoryMessageIsAcceptedForThePlayerOnly) {
	EXPECT_TRUE(GameMessageHandler::SenderMayTarget(EQUIP_INVENTORY, player.get(), *player));
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(EQUIP_INVENTORY, player.get(), *npc));
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(PICKUP_ITEM, player.get(), *npc));
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(PICKUP_CURRENCY, player.get(), *otherPlayer));
}

TEST_F(SenderTargetTests, SkillMessageIsAcceptedForThePossessedVehicle) {
	for (const auto id : { START_SKILL, SYNC_SKILL, REQUEST_SERVER_PROJECTILE_IMPACT, REQUEST_DIE, MODIFY_PLAYER_ZONE_STATISTIC }) {
		EXPECT_TRUE(GameMessageHandler::SenderMayTarget(id, player.get(), *player)) << static_cast<int>(id);
		EXPECT_TRUE(GameMessageHandler::SenderMayTarget(id, player.get(), *vehicle)) << static_cast<int>(id);
		EXPECT_FALSE(GameMessageHandler::SenderMayTarget(id, player.get(), *otherVehicle)) << static_cast<int>(id);
		EXPECT_FALSE(GameMessageHandler::SenderMayTarget(id, player.get(), *npc)) << static_cast<int>(id);
	}
}

TEST_F(SenderTargetTests, EachFamilyIsAcceptedForThePlayerAndNotForAnotherObject) {
	// One message per family: character, use/missions, possession, property editor, building, pets, trades, rails
	for (const auto id : { SET_FLAG, PARSE_CHAT_MESSAGE, REPORT_BUG, GET_HOT_PROPERTY_DATA, REQUEST_USE, RESPOND_TO_MISSION,
		DISMOUNT_COMPLETE, RESURRECT, PROPERTY_CONTENTS_FROM_CLIENT, BBB_SAVE_REQUEST, PET_TAMING_TRY_BUILD,
		CLIENT_TRADE_ACCEPT, CONFIRM_DONATION_ON_PLAYER, CANCEL_RAIL_MOVEMENT }) {
		EXPECT_TRUE(GameMessageHandler::IsForOwnPlayer(id)) << static_cast<int>(id);
		EXPECT_TRUE(GameMessageHandler::SenderMayTarget(id, player.get(), *player)) << static_cast<int>(id);
		EXPECT_FALSE(GameMessageHandler::SenderMayTarget(id, player.get(), *npc)) << static_cast<int>(id);
	}
}

TEST_F(SenderTargetTests, NoLoggedInPlayerIsNotAccepted) {
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(START_SKILL, nullptr, *player));
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(SET_FLAG, nullptr, *npc));
}

TEST_F(SenderTargetTests, MessagesForOtherObjectsAreNotChecked) {
	// Sent to world objects (named in the field, or the object itself), each with its own handling
	for (const auto id : { REQUEST_SERVER_OBJECT_INFO, READY_FOR_UPDATES, FIRE_EVENT_SERVER_SIDE, BUY_FROM_VENDOR,
		REQUEST_ACTIVITY_EXIT, COMMAND_PET, PLAY_EMOTE, CASTER_DEAD, SET_BUILD_MODE, START_BUILDING_WITH_ITEM,
		DONE_ARRANGING_WITH_ITEM, MODULAR_BUILD_FINISH, CONTROL_BEHAVIORS, PROPERTY_MODERATION_ACTION,
		ZONE_PROPERTY_MODEL_EQUIPPED, ZONE_PROPERTY_MODEL_ROTATED }) {
		EXPECT_FALSE(GameMessageHandler::IsForOwnPlayer(id)) << static_cast<int>(id);
		EXPECT_TRUE(GameMessageHandler::SenderMayTarget(id, player.get(), *npc)) << static_cast<int>(id);
	}
}

TEST_F(SenderTargetTests, ReadyForUpdatesForAnyObjectIsTakenQuietly) {
	EXPECT_TRUE(GameMessageHandler::SenderMayTarget(READY_FOR_UPDATES, player.get(), *npc));
	auto msg = GameMessageHandler::CreateReceived(READY_FOR_UPDATES);
	ASSERT_NE(msg, nullptr);
	const auto sent = PacketTestUtils::Capture([&] { GameMessageHandler::DeliverReceived(READY_FOR_UPDATES, *msg, *npc, GameMessageTestUtils::ClientAddress()); });
	EXPECT_TRUE(sent.empty());
}

TEST_F(SenderTargetTests, BuildExitConfirmationForTheHatIsThePlayers) {
	// The hat item is not an entity: the message is the player's, and accepted
	auto* const target = GameMessageHandler::GetClientTarget(HAT_ITEM, BUILD_EXIT_CONFIRMATION, player.get());
	ASSERT_EQ(target, player.get());
	EXPECT_TRUE(GameMessageHandler::SenderMayTarget(BUILD_EXIT_CONFIRMATION, player.get(), *target));

	// Named at another object, it stays that object's and is not accepted
	auto* const npcTarget = GameMessageHandler::GetClientTarget(NPC, BUILD_EXIT_CONFIRMATION, player.get());
	ASSERT_EQ(npcTarget, npc.get());
	EXPECT_FALSE(GameMessageHandler::SenderMayTarget(BUILD_EXIT_CONFIRMATION, player.get(), *npcTarget));

	// Other messages naming no entity have no target
	EXPECT_EQ(GameMessageHandler::GetClientTarget(HAT_ITEM, EQUIP_INVENTORY, player.get()), nullptr);
}

TEST_F(SenderTargetTests, ServerInternalSendToAnotherObjectStillReachesIt) {
	bool handled = false;
	npc->RegisterMsg(SET_TOOLTIP_FLAG, [&](GameMessages::GameMsg&) { handled = true; return true; });
	GameMessages::SetTooltipFlag flag;
	flag.target = NPC;
	EXPECT_TRUE(GameMessages::DeliverLocally(flag));
	EXPECT_TRUE(handled);
}

TEST_F(SenderTargetTests, IgnoredNotesAreLimitedPerAddress) {
	const auto first = Address(4001);
	const auto second = Address(4002);
	const auto start = std::chrono::steady_clock::now();
	uint32_t heldBack = 99;

	EXPECT_TRUE(GameMessageHandler::IgnoredNoteDue(first, start, heldBack));
	EXPECT_EQ(heldBack, 0u);
	EXPECT_FALSE(GameMessageHandler::IgnoredNoteDue(first, start + std::chrono::seconds(1), heldBack));
	EXPECT_FALSE(GameMessageHandler::IgnoredNoteDue(first, start + std::chrono::seconds(2), heldBack));

	// Another address has its own limit
	EXPECT_TRUE(GameMessageHandler::IgnoredNoteDue(second, start + std::chrono::seconds(2), heldBack));
	EXPECT_EQ(heldBack, 0u);

	// After the interval the next one is noted, with the count held back
	EXPECT_TRUE(GameMessageHandler::IgnoredNoteDue(first, start + GameMessageHandler::kIgnoredNoteInterval, heldBack));
	EXPECT_EQ(heldBack, 2u);
	EXPECT_FALSE(GameMessageHandler::IgnoredNoteDue(first, start + GameMessageHandler::kIgnoredNoteInterval + std::chrono::seconds(1), heldBack));
}

TEST_F(SenderTargetTests, EveryCheckedMessageIsOneTheServerReads) {
	for (uint16_t raw = 0; raw < 2048; ++raw) {
		const auto id = static_cast<MessageType::Game>(raw);
		if (GameMessageHandler::IsForOwnPlayer(id)) EXPECT_NE(GameMessageHandler::CreateReceived(id), nullptr) << static_cast<int>(id);
	}
}
