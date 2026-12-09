// CollectibleComponent.requirement_mission (a server-only table): collectibles of a mission to accept only count while
// the player has that mission.
#include "GameDependencies.h"

#include "BitStream.h"
#include "GameMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDCollectibleComponentTable.h"
#include "CDMissionsTable.h"
#include "CollectibleComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MissionMessages.h"
#include "ReceivedMsg.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "MissionComponent.h"

#include "tinyxml2.h"

#include <gtest/gtest.h>

class CollectibleComponentTests : public GameDependenciesTest {
protected:
	// Rows as in the 1.10.64 CDClient: 78 is the Ice Dragon Relic (requirement 2040, a mission to accept), 12 the Pirate
	// Flag (requirement 12, an achievement), 45 a test item (66666666, no such mission), 1 none
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:"); // MissionComponent counts the achievements
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		auto& collectibles = CDClientManager::GetEntriesMutable<CDCollectibleComponentTable>();
		collectibles[78] = { 78, 2040 };
		collectibles[12] = { 12, 12 };
		collectibles[45] = { 45, 66666666 };
		collectibles[1] = { 1, -1 };
		auto& missions = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		CDMissions relics{};
		relics.id = 2040;
		relics.isMission = true;
		missions.push_back(relics);
		CDMissions flags{};
		flags.id = 12;
		flags.isMission = false;
		missions.push_back(flags);
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDCollectibleComponentTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		TearDownDependencies();
	}

	static void GiveMission(MissionComponent& missions, const char* state) {
		tinyxml2::XMLDocument doc;
		const std::string xml = std::string(R"(<obj v="1"><mis><done/><cur><m id="2040" state=")") + state + R"("/></cur></mis></obj>)";
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
		missions.LoadFromSaveData(doc);
	}
};

TEST_F(CollectibleComponentTests, RequirementMissionIsRead) {
	Entity object(40, info);
	EXPECT_EQ(object.AddComponent<CollectibleComponent>(78, 5)->GetRequirementMission(), 2040);
	Entity other(41, info);
	EXPECT_EQ(other.AddComponent<CollectibleComponent>(999, 5)->GetRequirementMission(), -1); // no row
}

// LWOCollectibleComponent::Deserialize reads the 16-bit id on construction and nothing on an update. DLU wrote the id
// on updates too, which the client read as the next components' flag bits.
TEST_F(CollectibleComponentTests, TheIdIsWrittenOnConstructionOnly) {
	Entity object(22, info);
	auto* const collectible = object.AddComponent<CollectibleComponent>(78, 5);

	RakNet::BitStream construction;
	collectible->Serialize(construction, true);
	ASSERT_EQ(construction.GetNumberOfBitsUsed(), 16u);
	int16_t id{};
	construction.Read(id);
	EXPECT_EQ(id, 5);

	RakNet::BitStream update;
	collectible->Serialize(update, false);
	EXPECT_EQ(update.GetNumberOfBitsUsed(), 0u);
}

TEST_F(CollectibleComponentTests, AchievementsAndMissingMissionsAlwaysCount) {
	Entity player(42, info);
	player.AddComponent<MissionComponent>(-1);
	for (const int32_t component : { 12, 45, 1, 999 }) {
		Entity object(43, info);
		EXPECT_TRUE(object.AddComponent<CollectibleComponent>(component, 5)->CountsFor(player)) << component;
	}
}

TEST_F(CollectibleComponentTests, MissionCollectiblesCountOnlyWhileTheMissionIsAccepted) {
	Entity relic(44, info);
	const auto* const collectible = relic.AddComponent<CollectibleComponent>(78, 5);

	Entity player(45, info);
	auto* const missions = player.AddComponent<MissionComponent>(-1);
	EXPECT_FALSE(collectible->CountsFor(player)); // never offered

	GiveMission(*missions, "2"); // ACTIVE
	EXPECT_TRUE(collectible->CountsFor(player));
	GiveMission(*missions, "10"); // COMPLETE_ACTIVE (a repeat)
	EXPECT_TRUE(collectible->CountsFor(player));
	GiveMission(*missions, "1"); // AVAILABLE: offered, not accepted
	EXPECT_FALSE(collectible->CountsFor(player));

	Entity noMissions(46, info);
	EXPECT_FALSE(collectible->CountsFor(noMissions));
}

// A client's HasBeenCollected is acted on for the player that sent it only: the player it names must be the sender.
TEST_F(CollectibleComponentTests, HasBeenCollectedIsOnlyCountedForTheSender) {
	Entity player(0x1000000000000050LL, info);
	player.AddComponent<MissionComponent>(-1);
	Entity other(0x1000000000000051LL, info);
	other.AddComponent<MissionComponent>(-1);
	Game::entityManager->_addEntity(&player);
	Game::entityManager->_addEntity(&other);
	Entity object(40, info);
	object.AddComponent<CollectibleComponent>(1, 5); // collectible 5, no required mission
	Entity unnumbered(42, info);
	unnumbered.AddComponent<CollectibleComponent>(1, 0); // a collectible with no number is not one

	auto deliver = [&](Entity& to, const LWOOBJID named, Entity* const sender) {
		GameMessages::HasBeenCollected msg;
		msg.target = to.GetObjectID();
		msg.playerID = named;
		GameMessages::NetGameMsgEvent<GameMessages::HasBeenCollected> event(msg);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = sender;
		return to.HandleMsg(event);
	};
	// Another player, or an address with no player, naming the player
	EXPECT_FALSE(deliver(object, player.GetObjectID(), &other));
	EXPECT_FALSE(deliver(object, player.GetObjectID(), nullptr));
	// The sender naming another player, or none
	EXPECT_FALSE(deliver(object, other.GetObjectID(), &player));
	EXPECT_FALSE(deliver(object, 0x7777, &player));
	// Its own player collecting it
	EXPECT_TRUE(deliver(object, player.GetObjectID(), &player));
	EXPECT_FALSE(deliver(unnumbered, player.GetObjectID(), &player));

	// Through the dispatcher's wrapper (a server-internal send names any player)
	GameMessages::Received<GameMessages::HasBeenCollected> received;
	received.target = object.GetObjectID();
	received.playerID = other.GetObjectID();
	received.Handle(object, UNASSIGNED_SYSTEM_ADDRESS);

	Game::entityManager->_removeEntity(player.GetObjectID());
	Game::entityManager->_removeEntity(other.GetObjectID());
}

