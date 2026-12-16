// The jetpack pad (component 29, ArcadeComponent): its JetPackPadComponent row and what the pad does for its players
#include "GameDependencies.h"
#include "GameMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDJetPackPadComponentTable.h"
#include "ArcadeComponent.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "ScriptMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>
#include <memory>

using namespace GameMessageTestUtils;

namespace {
	// The four rows of the client's table, as it ships them (an empty LOT column is NULL)
	void LoadJetPackPadRows() {
		if (!CDClientDatabase::isConnected) CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("DROP TABLE IF EXISTS JetPackPadComponent;");
		CDClientDatabase::ExecuteDML(
			"CREATE TABLE JetPackPadComponent (id INTEGER, xDistance REAL, yDistance REAL, warnDistance REAL, "
			"lotBlocker INTEGER, lotWarningVolume INTEGER);");
		CDClientDatabase::ExecuteDML(
			"INSERT INTO JetPackPadComponent VALUES "
			"(1, 0.0, 0.0, 0.0, 14532, 15842), (2, 60.0, 80.0, 22.0, NULL, NULL), "
			"(3, 50.0, 28.0, 15.0, NULL, NULL), (4, 0.0, 0.0, 0.0, 16044, 15842), (5, NULL, NULL, NULL, NULL, NULL);");
		CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
		CDJetPackPadComponentTable::Instance().LoadValuesFromDatabase();
	}
}

TEST(JetPackPadComponentTableTests, TheDistancesAndBlockerLotsAreRead) {
	LoadJetPackPadRows();
	const auto& table = CDJetPackPadComponentTable::Instance();

	const auto* blocker = table.GetByID(1);
	ASSERT_NE(blocker, nullptr);
	EXPECT_EQ(blocker->xDistance, 0.0f);
	EXPECT_EQ(blocker->yDistance, 0.0f);
	EXPECT_EQ(blocker->warnDistance, 0.0f);
	EXPECT_EQ(blocker->lotBlocker, 14532);
	EXPECT_EQ(blocker->lotWarningVolume, 15842);

	const auto* distance = table.GetByID(2);
	ASSERT_NE(distance, nullptr);
	EXPECT_EQ(distance->xDistance, 60.0f);
	EXPECT_EQ(distance->yDistance, 80.0f);
	EXPECT_EQ(distance->warnDistance, 22.0f);
	EXPECT_EQ(distance->lotBlocker, LOT_NULL);
	EXPECT_EQ(distance->lotWarningVolume, LOT_NULL);

	EXPECT_EQ(table.GetByID(3)->yDistance, 28.0f);
	EXPECT_EQ(table.GetByID(4)->lotBlocker, 16044);
	EXPECT_EQ(table.GetByID(6), nullptr);
	CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
}

// An empty column keeps the client's default: no limits, a 15 warning distance and no blocker
TEST(JetPackPadComponentTableTests, AnEmptyColumnKeepsTheClientsDefault) {
	LoadJetPackPadRows();
	const auto* row = CDJetPackPadComponentTable::Instance().GetByID(5);
	ASSERT_NE(row, nullptr);
	EXPECT_EQ(row->xDistance, 0.0f);
	EXPECT_EQ(row->yDistance, 0.0f);
	EXPECT_EQ(row->warnDistance, 15.0f);
	EXPECT_EQ(row->lotBlocker, LOT_NULL);
	EXPECT_EQ(row->lotWarningVolume, LOT_NULL);
	CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
}

// The pads a player steps on, and what the server sends for them
class JetPackPadTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID PAD = 0x1000000000000010LL;
	static constexpr LWOOBJID OTHER_PAD = 0x1000000000000011LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> pad;
	std::unique_ptr<Entity> otherPad;

	void SetUp() override {
		SetUpDependencies();
		LoadJetPackPadRows();
		auto playerInfo = info;
		playerInfo.lot = 1;
		player = std::make_unique<Entity>(PLAYER, playerInfo);
		Game::entityManager->_addEntity(player.get());
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());

		pad = MakePad(PAD, 14593, 2);
		otherPad = MakePad(OTHER_PAD, 14595, 3);
	}

	void TearDown() override {
		for (auto* const entity : { pad.get(), otherPad.get(), player.get() }) Game::entityManager->_removeEntity(entity->GetObjectID());
		pad.reset();
		otherPad.reset();
		player.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> MakePad(const LWOOBJID id, const LOT lot, const int32_t row) {
		auto padInfo = info;
		padInfo.lot = lot;
		auto entity = std::make_unique<Entity>(id, padInfo);
		entity->AddComponent<ArcadeComponent>(row)->Startup();
		Game::entityManager->_addEntity(entity.get());
		return entity;
	}

	std::vector<CapturedPacket> StepOn(Entity& onto, Entity* who) {
		GameMessages::CollisionPhantom collision;
		collision.other = who;
		return Capture([&] { onto.HandleMsg(collision); });
	}
};

// The client reads nothing for the pad, at construction or after
TEST_F(JetPackPadTests, ThePadWritesNoReplicaData) {
	for (const bool construction : { true, false }) {
		RakNet::BitStream stream;
		pad->GetComponent<ArcadeComponent>()->Serialize(stream, construction);
		EXPECT_EQ(stream.GetNumberOfBitsUsed(), 0u);
	}
}

// A distance pad keeps its row; a blocker pad has no distances, as the client reads it
TEST_F(JetPackPadTests, TheRowIsReadAsTheClientReadsIt) {
	const auto* const distance = pad->GetComponent<ArcadeComponent>();
	EXPECT_EQ(distance->GetXDistance(), 60.0f);
	EXPECT_EQ(distance->GetYDistance(), 80.0f);
	EXPECT_EQ(distance->GetWarnDistance(), 22.0f);
	EXPECT_EQ(distance->GetLotBlocker(), LOT_NULL);

	auto blocker = MakePad(0x1000000000000012LL, 14430, 1);
	const auto* const blockerPad = blocker->GetComponent<ArcadeComponent>();
	EXPECT_EQ(blockerPad->GetLotBlocker(), 14532);
	EXPECT_EQ(blockerPad->GetLotWarningVolume(), 15842);
	EXPECT_EQ(blockerPad->GetWarnDistance(), 0.0f);
	Game::entityManager->_removeEntity(blocker->GetObjectID());

	// No row (the pads with component 0): no limits, the default warning distance
	auto noRow = MakePad(0x1000000000000013LL, 2802, 0);
	EXPECT_EQ(noRow->GetComponent<ArcadeComponent>()->GetWarnDistance(), 15.0f);
	EXPECT_EQ(noRow->GetComponent<ArcadeComponent>()->GetXDistance(), 0.0f);
	Game::entityManager->_removeEntity(noRow->GetObjectID());
}

// Stepping on a pad starts the player on it, on the player's own client only; stepping on it again sends nothing
TEST_F(JetPackPadTests, SteppingOnAPadStartsThePlayerOnIt) {
	auto packets = StepOn(*pad, player.get());
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_EQ(packets[0].sysAddr, ClientAddress());
	EXPECT_FALSE(packets[0].broadcast);
	const auto added = SentGameMessages<GameMessages::AddPlayerJetPackPad>(packets);
	ASSERT_EQ(added.size(), 1u);
	EXPECT_EQ(added[0].target, PAD);
	EXPECT_EQ(added[0].playerID, PLAYER);
	EXPECT_TRUE(pad->GetComponent<ArcadeComponent>()->HasPlayer(PLAYER));

	EXPECT_TRUE(StepOn(*pad, player.get()).empty());
}

// Another pad takes the player over: the player gets JetPackPadEntered, broadcast, so the old pad lets go
TEST_F(JetPackPadTests, AnotherPadTakesThePlayerOver) {
	StepOn(*pad, player.get());
	const auto packets = StepOn(*otherPad, player.get());
	ASSERT_EQ(SentGameMessageIds(packets), (std::vector<MessageType::Game>{ MessageType::Game::ADD_PLAYER_JET_PACK_PAD, MessageType::Game::JET_PACK_PAD_ENTERED }));
	EXPECT_EQ(SentGameMessages<GameMessages::AddPlayerJetPackPad>(packets)[0].target, OTHER_PAD);
	const auto entered = SentGameMessages<GameMessages::JetPackPadEntered>(packets);
	ASSERT_EQ(entered.size(), 1u);
	EXPECT_EQ(entered[0].target, PLAYER);
	EXPECT_EQ(entered[0].padID, OTHER_PAD);
	EXPECT_EQ(entered[0].playerID, PLAYER);
	EXPECT_TRUE(packets[1].broadcast);
	EXPECT_FALSE(pad->GetComponent<ArcadeComponent>()->HasPlayer(PLAYER));
	EXPECT_TRUE(otherPad->GetComponent<ArcadeComponent>()->HasPlayer(PLAYER));

	// Back on the first pad: started again there
	EXPECT_EQ(SentGameMessageIds(StepOn(*pad, player.get())).size(), 2u);
}

// Only players are started; nothing else stepping on the pad sends anything
TEST_F(JetPackPadTests, OnlyPlayersAreStarted) {
	EXPECT_TRUE(StepOn(*pad, otherPad.get()).empty());
	EXPECT_TRUE(StepOn(*pad, nullptr).empty());
}

// A pad the player's client makes again, or loses from view, has no players: the next step starts the player again
TEST_F(JetPackPadTests, APadMadeAgainOnTheClientStartsThePlayerAgain) {
	StepOn(*pad, player.get());
	pad->OnLeaveScope(*player);
	EXPECT_FALSE(pad->GetComponent<ArcadeComponent>()->HasPlayer(PLAYER));
	EXPECT_EQ(StepOn(*pad, player.get()).size(), 1u);
	pad->OnEnterScope(*player);
	EXPECT_EQ(StepOn(*pad, player.get()).size(), 1u);
}
