// A client SetFlag for a flag marked PlayerFlags.OnlySetByServer is ignored: the client's own flag component refuses
// to set these (LWOFlagComponent::SendMessage), and none of the 205 live client SetFlag messages named one.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "Character.h"
#include "Entity.h"
#include "FlagComponent.h"
#include "MissionMessages.h"
#include "User.h"

#include "GameMessageTestUtils.h"

#include <gtest/gtest.h>
#include <memory>

namespace {
	constexpr int32_t SERVER_ONLY_FLAG = 1110;
	constexpr int32_t CLIENT_FLAG = 1111;
	constexpr int32_t UNLISTED_FLAG = 1112;
}

class SetFlagServerOnlyTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("INSERT INTO PlayerFlags VALUES (1110, 0, 1, 0), (1111, 0, 0, 0);");
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		entity = std::make_unique<Entity>(1, info);
		entity->AddComponent<FlagComponent>(-1);
		entity->SetCharacter(character.get());
		character->SetEntity(entity.get());
	}

	void TearDown() override {
		entity->SetCharacter(nullptr);
		entity.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	void ClientSetsFlag(const int32_t flag, const bool value) {
		GameMessages::SetFlag setFlag;
		setFlag.iFlagID = flag;
		setFlag.bFlag = value;
		// As a client's message for its own player (what Received hands the player's components)
		GameMessages::SetFlagEvent event(setFlag);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = entity.get();
		entity->HandleMsg(event);
	}

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> entity;
};

TEST_F(SetFlagServerOnlyTests, ClientCannotSetAServerOnlyFlag) {
	ClientSetsFlag(SERVER_ONLY_FLAG, true);
	EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(SERVER_ONLY_FLAG));
}

// A flag the server set stays set: the client cannot clear it either, and nothing saved is dropped
TEST_F(SetFlagServerOnlyTests, ClientCannotClearAServerOnlyFlag) {
	entity->GetComponent<FlagComponent>()->SetFlag(SERVER_ONLY_FLAG, true);
	ClientSetsFlag(SERVER_ONLY_FLAG, false);
	EXPECT_TRUE(entity->GetComponent<FlagComponent>()->GetFlag(SERVER_ONLY_FLAG));
}

// Every other flag is set and cleared as before, with or without a PlayerFlags row
TEST_F(SetFlagServerOnlyTests, OtherFlagsAreStillSetByTheClient) {
	for (const auto flag : { CLIENT_FLAG, UNLISTED_FLAG }) {
		ClientSetsFlag(flag, true);
		EXPECT_TRUE(entity->GetComponent<FlagComponent>()->GetFlag(flag));
		ClientSetsFlag(flag, false);
		EXPECT_FALSE(entity->GetComponent<FlagComponent>()->GetFlag(flag));
	}
}
