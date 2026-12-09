#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDLevelProgressionLookupTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "GhostComponent.h"
#include "MovementMessages.h"
#include "LevelProgressionComponent.h"
#include "ZoneMessages.h"
#include "EntityManager.h"
#include "PlayerMessages.h"
#include "PossessableComponent.h"
#include "PropertyMessages.h"
#include "RacingMessages.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// A script that counts the celebrations it was told ended
	class CountsCelebrations final : public CppScripts::Script {
	public:
		int told = 0;
		void NotifyCelebrationCompleted(Entity* self, Entity* player) override { ++told; }
	};
}

// The messages a client sends for its own character are handled by the player's CharacterComponent, and only when the
// player that sent them is the target.
class CharacterReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other; // another player, whose messages must not act on the first
	std::unique_ptr<Character> character;
	CharacterComponent* characterComponent{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		info.lot = 1; // a player
		entity = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		characterComponent = entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->InitializeStatisticsFromString("");
		other = std::make_unique<Entity>(PLAYER + 1, info);
		Game::entityManager->_addEntity(entity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		character.reset();
		TearDownDependencies();
	}

	// Delivers a message to the player as a client at the player's address sending it as `sender` (nullptr: an
	// address with no player), the way Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity* const sender) {
		msg.target = PLAYER;
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return entity->HandleMsg(event);
	}
};

TEST_F(CharacterReceivedTests, SetTooltipFlag) {
	GameMessages::SetTooltipFlag msg;
	msg.iToolTip = 3;
	msg.bFlag = true;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_EQ(characterComponent->GetTooltipFlags(), 0u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_NE(characterComponent->GetTooltipFlags(), 0u);
	msg.bFlag = false;
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetTooltipFlags(), 0u);
}

TEST_F(CharacterReceivedTests, SetLastCustomBuild) {
	GameMessages::SetLastCustomBuild msg;
	msg.tokenizedLOTList = u"1:1;1:2;1:3;";

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_TRUE(characterComponent->GetLastRocketConfig().empty());
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetLastRocketConfig(), msg.tokenizedLOTList);
}

TEST_F(CharacterReceivedTests, ModifyPlayerZoneStatistic) {
	GameMessages::ModifyPlayerZoneStatistic msg;
	msg.statName = u"CoinsCollected";
	msg.statValue = 7;
	msg.zoneID = 1200;

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(characterComponent->GetZoneStatistics().count(1200), 0u);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetZoneStatistics().at(1200).m_CoinsCollected, 7u);
}

TEST_F(CharacterReceivedTests, UpdatePlayerStatistic) {
	GameMessages::UpdatePlayerStatistic msg;
	msg.updateID = static_cast<int32_t>(StatisticID::CurrencyCollected);
	msg.updateValue = 9;
	const auto before = characterComponent->StatisticsToString();

	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(characterComponent->StatisticsToString(), before);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_NE(characterComponent->StatisticsToString(), before);
	EXPECT_EQ(characterComponent->StatisticsToString().substr(0, 2), "9;");
}

TEST_F(CharacterReceivedTests, CelebrationCompletedTellsTheScriptsThatAskedToHear) {
	CountsCelebrations script;
	auto subscriber = std::make_unique<Entity>(PLAYER + 5, info);
	Game::entityManager->_addEntity(subscriber.get());
	entity->Subscribe(subscriber->GetObjectID(), &script, "CelebrationCompleted");

	GameMessages::CelebrationCompleted msg;
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_EQ(script.told, 0);
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(script.told, 1);
	Game::entityManager->_removeEntity(PLAYER + 5);
}

// A chat line that is not a command does nothing; another sender's is not even looked at
TEST_F(CharacterReceivedTests, ParseChatMessageOnlyForTheSender) {
	GameMessages::ParseChatMessage msg;
	msg.wsString = u"hello";
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_TRUE(Deliver(msg, entity.get()));
}

TEST_F(CharacterReceivedTests, ReportBugAndHotPropertiesOnlyForTheSender) {
	GameMessages::ReportBug bug;
	EXPECT_FALSE(Deliver(bug, other.get()));
	EXPECT_FALSE(Deliver(bug, nullptr));
	GameMessages::GetHotPropertyData hot;
	EXPECT_FALSE(Deliver(hot, other.get()));
	EXPECT_FALSE(Deliver(hot, nullptr));
}

// The sender's own request is answered with the news screen's list, from its own character
TEST_F(CharacterReceivedTests, HotPropertiesAreAnsweredToTheSender) {
	auto& server = *static_cast<dServerMock*>(Game::server);
	server.ClearSentPackets();
	GameMessages::GetHotPropertyData hot;
	EXPECT_TRUE(Deliver(hot, entity.get()));
	int answers = 0;
	for (const auto& packet : server.GetSentPackets()) {
		RakNet::BitStream bitStream(const_cast<uint8_t*>(packet.bytes.data()), packet.bytes.size(), false);
		LWOOBJID target{};
		MessageType::Game id{};
		if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, id)) continue;
		if (id != MessageType::Game::SEND_HOT_PROPERTY_DATA) continue;
		EXPECT_EQ(target, PLAYER);
		GameMessages::NewsSendHotPropertiesInfoToClient answer;
		EXPECT_TRUE(answer.Deserialize(bitStream));
		++answers;
	}
	EXPECT_EQ(answers, 1);
}

// Messages a client may send that nothing is done with are still taken by the character
TEST_F(CharacterReceivedTests, VerifyAckAndLeaderboardSummaryAreTaken) {
	EXPECT_TRUE(Deliver(GameMessages::VerifyAck{}, entity.get()));
	EXPECT_TRUE(Deliver(GameMessages::SendActivitySummaryLeaderboardData{}, entity.get()));
}

// The client tells its own player when it finished loading an assembly's parts; the server does nothing with it
TEST_F(CharacterReceivedTests, ModularAssemblyNIFCompletedIsOnlyHeardFromTheOwnPlayer) {
	GameMessages::ModularAssemblyNIFCompleted msg;
	msg.objectID = 0x1000000000000099LL;
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
}

// An object that is not a character takes none of them
TEST_F(CharacterReceivedTests, AnObjectWithoutACharacterHandlesNone) {
	GameMessages::NetGameMsgEvent<GameMessages::SetTooltipFlag> event;
	EXPECT_FALSE(other->HandleMsg(event));
}

// A player's PlayerLoaded: only the player that sent it is reported as loaded
TEST_F(CharacterReceivedTests, PlayerLoadedOnlyForTheSender) {
	GameMessages::PlayerLoaded msg;
	msg.playerID = PLAYER;
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	EXPECT_FALSE(entity->GetPlayerReadyForUpdates());
}

// The level a player is raised to needs the score for it, and the message only counts for the player that sent it
TEST_F(CharacterReceivedTests, LevelProcessingOnlyForTheSender) {
	auto* const level = entity->AddComponent<LevelProgressionComponent>(-1);
	CDLevelProgressionLookup next{};
	next.id = level->GetLevel() + 1;
	next.requiredUScore = 100;
	CDClientManager::GetEntriesMutable<CDLevelProgressionLookupTable>() = { next };
	const auto before = level->GetLevel();
	characterComponent->SetUScore(10, 0);
	GameMessages::NotifyServerLevelProcessingComplete msg;
	EXPECT_FALSE(Deliver(msg, other.get()));
	EXPECT_FALSE(Deliver(msg, nullptr));
	// The sender with too little score: handled, and the level stays
	EXPECT_TRUE(Deliver(msg, entity.get()));
	EXPECT_EQ(level->GetLevel(), before);
	CDClientManager::GetEntriesMutable<CDLevelProgressionLookupTable>().clear();
}

// The ghost reference point the client overrides its ghosting with, only for the player that sent it
TEST_F(CharacterReceivedTests, GhostReferenceMessagesOnlyForTheSender) {
	auto* const ghost = entity->AddComponent<GhostComponent>(-1);
	other->AddComponent<GhostComponent>(-1);

	GameMessages::ToggleGhostReferenceOverride toggle;
	toggle.bOverride = true;
	EXPECT_FALSE(Deliver(toggle, other.get()));
	EXPECT_FALSE(Deliver(toggle, nullptr));
	EXPECT_FALSE(ghost->GetGhostOverride());
	EXPECT_TRUE(Deliver(toggle, entity.get()));
	EXPECT_TRUE(ghost->GetGhostOverride());

	GameMessages::SetGhostReferencePosition position;
	position.pos = NiPoint3(1.0f, 2.0f, 3.0f);
	EXPECT_FALSE(Deliver(position, other.get()));
	EXPECT_EQ(ghost->GetGhostOverridePoint(), NiPoint3Constant::ZERO);
	EXPECT_TRUE(Deliver(position, entity.get()));
	EXPECT_EQ(ghost->GetGhostOverridePoint(), NiPoint3(1.0f, 2.0f, 3.0f));

	// The distance scale is taken and not used
	EXPECT_TRUE(Deliver(GameMessages::ModifyGhostingDistance{}, entity.get()));
}

// While racing, live clients send the player's zone statistics and ghosting point to the car the player drives; the
// car hands them to its driver, and only when the sender is that driver
class CharacterReceivedThroughCarTests : public CharacterReceivedTests {
protected:
	static constexpr LWOOBJID CAR = 0x1000000000000010LL;
	std::unique_ptr<Entity> car;
	PossessableComponent* possessable{};

	void SetUp() override {
		CharacterReceivedTests::SetUp();
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		info.lot = 8092; // a racing car
		car = std::make_unique<Entity>(CAR, info);
		possessable = car->AddComponent<PossessableComponent>(-1);
		possessable->SetPossessor(PLAYER);
	}

	void TearDown() override {
		car.reset();
		CharacterReceivedTests::TearDown();
	}

	template<typename Msg>
	bool DeliverToCar(Msg msg, Entity* const sender) {
		msg.target = CAR;
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return car->HandleMsg(event);
	}
};

TEST_F(CharacterReceivedThroughCarTests, ModifyPlayerZoneStatisticReachesTheDriver) {
	GameMessages::ModifyPlayerZoneStatistic msg;
	msg.statName = u"CoinsCollected";
	msg.statValue = 4;
	msg.zoneID = 1203;

	EXPECT_FALSE(DeliverToCar(msg, other.get()));
	EXPECT_FALSE(DeliverToCar(msg, nullptr));
	EXPECT_EQ(characterComponent->GetZoneStatistics().count(1203), 0u);
	EXPECT_TRUE(DeliverToCar(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetZoneStatistics().at(1203).m_CoinsCollected, 4u);

	// Not once the player left the car
	possessable->SetPossessor(LWOOBJID_EMPTY);
	EXPECT_FALSE(DeliverToCar(msg, entity.get()));
	EXPECT_EQ(characterComponent->GetZoneStatistics().at(1203).m_CoinsCollected, 4u);
}

TEST_F(CharacterReceivedThroughCarTests, SetGhostReferencePositionReachesTheDriver) {
	auto* const ghost = entity->AddComponent<GhostComponent>(-1);
	GameMessages::SetGhostReferencePosition position;
	position.pos = NiPoint3(4.0f, 5.0f, 6.0f);

	EXPECT_FALSE(DeliverToCar(position, other.get()));
	EXPECT_EQ(ghost->GetGhostOverridePoint(), NiPoint3Constant::ZERO);
	EXPECT_TRUE(DeliverToCar(position, entity.get()));
	EXPECT_EQ(ghost->GetGhostOverridePoint(), NiPoint3(4.0f, 5.0f, 6.0f));
}

TEST_F(CharacterReceivedThroughCarTests, ToggleGhostReferenceOverrideReachesTheDriver) {
	auto* const ghost = entity->AddComponent<GhostComponent>(-1);
	GameMessages::ToggleGhostReferenceOverride toggle;
	toggle.bOverride = true;

	EXPECT_FALSE(DeliverToCar(toggle, other.get()));
	EXPECT_FALSE(ghost->GetGhostOverride());
	EXPECT_TRUE(DeliverToCar(toggle, entity.get()));
	EXPECT_TRUE(ghost->GetGhostOverride());
}
