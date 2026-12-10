#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "GameMessageHandler.h"
#include "ePlayerFlag.h"
#include "Entity.h"
#include "User.h"
#include "EntityManager.h"
#include "FlagComponent.h"
#include "GameMessages.h"
#include "MissionMessages.h"
#include "ReceivedMsg.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The flag component answers GetFlag and the client's SetFlag. A client's SetFlag is only acted on for the player
// that sent it.
class FlagReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr int32_t FLAG = 1111;
	static constexpr int32_t SERVER_ONLY_FLAG = 1110;
	static constexpr int32_t NEWS_SCREEN_FLAG = 114;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other;
	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("INSERT INTO PlayerFlags VALUES (1110, 0, 1, 0);");
		entity = std::make_unique<Entity>(PLAYER, info);
		entity->AddComponent<FlagComponent>(-1);
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		entity->SetCharacter(character.get());
		character->SetEntity(entity.get());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		other->AddComponent<FlagComponent>(-1);
	}

	void TearDown() override {
		entity->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	bool Deliver(const bool set, const int32_t flag, Entity* const sender, const bool fromClient = true) {
		GameMessages::SetFlag msg;
		msg.target = PLAYER;
		msg.bFlag = set;
		msg.iFlagID = flag;
		GameMessages::SetFlagEvent event(msg);
		if (fromClient) {
			event.sysAddr = ClientAddress();
			event.sender = sender;
		}
		return entity->HandleMsg(event);
	}
};

TEST_F(FlagReceivedTests, TheClientSetsAndClearsItsOwnFlag) {
	EXPECT_TRUE(Deliver(true, FLAG, entity.get()));
	EXPECT_TRUE(entity->GetComponent<FlagComponent>()->GetFlag(FLAG));
	EXPECT_TRUE(Deliver(false, FLAG, entity.get()));
	EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(FLAG));
}

// Another player's, or an address with no player, cannot set a flag for it
TEST_F(FlagReceivedTests, SetFlagFromAnotherSenderDoesNothing) {
	EXPECT_FALSE(Deliver(true, FLAG, other.get()));
	EXPECT_FALSE(Deliver(true, FLAG, nullptr));
	EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(FLAG));
}

// A message for an object that is not the sender's player is not acted on
TEST_F(FlagReceivedTests, SetFlagSentToAnotherObjectDoesNothing) {
	GameMessages::SetFlag msg;
	msg.target = PLAYER + 1;
	msg.bFlag = true;
	msg.iFlagID = FLAG;
	GameMessages::SetFlagEvent event(msg);
	event.sysAddr = ClientAddress();
	event.sender = entity.get();
	EXPECT_FALSE(other->HandleMsg(event));
	EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(FLAG));
}

// The client refuses a flag only the server sets; the server itself still sets it
TEST_F(FlagReceivedTests, AServerOnlyFlagIsSetOnlyByTheServer) {
	EXPECT_TRUE(Deliver(true, SERVER_ONLY_FLAG, entity.get()));
	EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(SERVER_ONLY_FLAG));
	EXPECT_TRUE(Deliver(true, SERVER_ONLY_FLAG, nullptr, false));
	EXPECT_TRUE(entity->GetComponent<FlagComponent>()->GetFlag(SERVER_ONLY_FLAG));
}

TEST_F(FlagReceivedTests, TheNewsScreenFlagMarksTheFirstLoad) {
	Deliver(false, NEWS_SCREEN_FLAG, entity.get());
	EXPECT_FALSE(entity->GetVar<bool>(u"dlu_first_time_load"));
	Deliver(true, NEWS_SCREEN_FLAG, entity.get());
	EXPECT_TRUE(entity->GetVar<bool>(u"dlu_first_time_load"));
}

TEST_F(FlagReceivedTests, GetFlagAnswersFromTheFlags) {
	entity->GetComponent<FlagComponent>()->SetFlag(FLAG, true);
	GameMessages::GetFlag msg;
	msg.flagID = FLAG;
	msg.target = PLAYER;
	EXPECT_TRUE(entity->HandleMsg(msg));
	EXPECT_TRUE(msg.flag);
	msg.flagID = FLAG + 1;
	msg.flag = true;
	EXPECT_TRUE(entity->HandleMsg(msg));
	EXPECT_FALSE(msg.flag);
}

// The flag component is the one that handles it: an object without one does not
TEST_F(FlagReceivedTests, AnObjectWithoutTheComponentHandlesNothing) {
	Entity bare(PLAYER + 2, info);
	GameMessages::GetFlag msg;
	EXPECT_FALSE(bare.HandleMsg(msg));
}

// The faction token question of the loot drops is the character component's, answered from the faction flags
TEST_F(FlagReceivedTests, TheCharacterComponentAnswersTheFactionTokenType) {
	GameMessages::GetFactionTokenType none;
	EXPECT_FALSE(entity->HandleMsg(none)); // no character component yet

	entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");

	GameMessages::GetFactionTokenType noFaction;
	EXPECT_FALSE(entity->HandleMsg(noFaction)); // in no faction
	EXPECT_EQ(noFaction.tokenType, LOT_NULL);

	const std::pair<ePlayerFlag, LOT> factions[] = {
		{ ePlayerFlag::ASSEMBLY_FACTION, 8318 }, { ePlayerFlag::SENTINEL_FACTION, 8319 },
		{ ePlayerFlag::PARADOX_FACTION, 8320 }, { ePlayerFlag::VENTURE_FACTION, 8321 } };
	for (const auto& [flag, token] : factions) {
		entity->GetComponent<FlagComponent>()->SetFlag(flag, true);
		GameMessages::GetFactionTokenType msg;
		EXPECT_TRUE(entity->HandleMsg(msg));
		EXPECT_EQ(msg.tokenType, token);
		entity->GetComponent<FlagComponent>()->SetFlag(flag, false);
	}
}

// A server-internal question: no client packet can name it
TEST_F(FlagReceivedTests, TheFactionTokenTypeIsNotAClientMessage) {
	EXPECT_EQ(GameMessageHandler::CreateReceived(MessageType::Game::GET_FACTION_TOKEN_TYPE), nullptr);
}
