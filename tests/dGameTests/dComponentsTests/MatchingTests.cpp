#include "GameDependencies.h"

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "ChatPackets.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "LDFFormat.h"
#include "ScriptComponent.h"
#include "ScriptedActivityComponent.h"

#include <climits>
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	// Answers MatchGetDataForPlayer as the instancer scripts do: approves only a dropped item and keeps it
	class MatchProbe final : public CppScripts::Script {
	public:
		int asked = 0;
		std::string choice;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&MatchProbe::OnMatchGetDataForPlayer>();
		}
		void OnMatchGetDataForPlayer(Entity* self, GameMessages::MatchGetDataForPlayer& msg) {
			++asked;
			const auto it = msg.playerChoices.values.find(u"droppedItem");
			if (it == msg.playerChoices.values.end()) return;
			choice = it->second->GetValueAsString();
			msg.finalValues.Insert<std::string>(u"droppedItem", choice);
			msg.bOK = true;
		}
	};
}

// A match's MatchGetDataForPlayer: its script approves the join (bOK) and keeps values for the match's map, which go
// with the player when the match starts. Only a join with an activator (a dropped car) is asked.
class MatchingTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID ACTIVITY = 0x1000000000000030LL;
	static constexpr LWOMAPID RACE_MAP = 1203;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> activity;
	std::unique_ptr<Character> character;
	ScriptedActivityComponent* activityComponent{};
	MatchProbe script;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		info.lot = 1;
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		character = Load("<obj v=\"1\"><char cc=\"1\"/></obj>");
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		info.lot = 0;
		activity = std::make_unique<Entity>(ACTIVITY, info);
		activityComponent = activity->AddComponent<ScriptedActivityComponent>(-1);
		activityComponent->SetInstanceMapID(UINT_MAX); // no lobby: a join starts an instance here
		activity->AddComponent<ScriptComponent>(-1)->SetScript(&script);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(activity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(ACTIVITY);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		activity.reset();
		character.reset();
		TearDownDependencies();
	}

	static std::unique_ptr<Character> Load(const std::string& xml) {
		auto loaded = std::make_unique<Character>(1, nullptr);
		loaded->_setXmlData(xml);
		loaded->_doQuickXMLDataParse();
		return loaded;
	}
};

TEST_F(MatchingTests, AScriptThatDoesNotApproveRefusesTheJoin) {
	const auto responses = SentGameMessages<GameMessages::MatchResponse>(Capture([&] { activityComponent->MatchJoin(player.get(), "", ACTIVITY); }));
	EXPECT_EQ(script.asked, 1);
	EXPECT_FALSE(activityComponent->IsPlayedBy(PLAYER));
	ASSERT_EQ(responses.size(), 1u);
	EXPECT_EQ(responses[0].response, ActivityComponent::MATCH_RESPONSE_REFUSED);
}

TEST_F(MatchingTests, AnApprovedJoinJoinsAndTheValuesGoWithThePlayer) {
	activityComponent->MatchJoin(player.get(), "droppedItem=13:1152921504606847100\n", ACTIVITY);
	EXPECT_EQ(script.choice, "1152921504606847100");
	EXPECT_TRUE(activityComponent->IsPlayedBy(PLAYER));

	ChatPackets::MatchTransfer transfer;
	transfer.zoneID = LWOZONEID(RACE_MAP, 1, 0);
	transfer.players = { PLAYER }; // no server: the transfer fails, the values are still saved
	activityComponent->StartMatch(transfer);
	const auto taken = character->TakeMatchingConfig(RACE_MAP);
	ASSERT_TRUE(taken.values.contains(u"droppedItem"));
	EXPECT_EQ(taken.values.at(u"droppedItem")->GetValueAsString(), "1152921504606847100");
}

// With an activator someone has to approve: an activator nobody answers for refuses the join
TEST_F(MatchingTests, NoAnswerRefusesAJoinWithAnActivator) {
	auto plain = std::make_unique<Entity>(ACTIVITY + 1, info);
	Game::entityManager->_addEntity(plain.get());
	const auto responses = SentGameMessages<GameMessages::MatchResponse>(Capture([&] { activityComponent->MatchJoin(player.get(), "droppedItem=13:5\n", ACTIVITY + 1); }));
	Game::entityManager->_removeEntity(ACTIVITY + 1);
	EXPECT_FALSE(activityComponent->IsPlayedBy(PLAYER));
	ASSERT_EQ(responses.size(), 1u);
	EXPECT_NE(responses[0].response, 0);
}

// A plain join (no activator) asks nothing and joins
TEST_F(MatchingTests, APlainJoinAsksNothing) {
	activityComponent->MatchJoin(player.get(), "", LWOOBJID_EMPTY);
	EXPECT_EQ(script.asked, 0);
	EXPECT_TRUE(activityComponent->IsPlayedBy(PLAYER));
}
