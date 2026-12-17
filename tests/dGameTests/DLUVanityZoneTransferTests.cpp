// The vanity zone transfer object (scripts\02_server\DLU\DLUVanityZoneTransfer.lua): using it sends the player to the
// zone in its config
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MasterPackets.h"
#include "PacketTestUtils.h"
#include "ObjectMessages.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "eStateChangeType.h"
#include "eTerminateType.h"
#include "02_server/DLU/DLUVanityZoneTransfer.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

class DLUVanityZoneTransferTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OBJECT = 0x0000400000000040LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> object;
	std::unique_ptr<Character> character;
	CppScripts::Script* script{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());
		info.lot = 2224;
		object = std::make_unique<Entity>(OBJECT, info);
		object->Initialize();
		script = CppScripts::GetScript(object.get(), "scripts\\02_server\\DLU\\DLUVanityZoneTransfer.lua");
		object->AddComponent<ScriptComponent>(-1)->SetScript(script);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(object.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		object.reset();
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	void Use() {
		GameMessages::RequestUse use;
		GameMessages::RequestUseEvent event(use, *player);
		ScriptComponent::Forward(*object, event);
	}

	static std::vector<std::vector<uint8_t>>& Master() { return static_cast<dServerMock*>(Game::server)->masterPackets; }

	static uint32_t RequestedZone(const std::vector<uint8_t>& bytes) {
		RakNet::BitStream stream(const_cast<uint8_t*>(bytes.data()), bytes.size(), false);
		MasterPackets::RequestZoneTransfer request;
		EXPECT_TRUE(request.ReadHeader(stream));
		EXPECT_TRUE(request.Deserialize(stream));
		return request.zoneID;
	}
};

TEST_F(DLUVanityZoneTransferTests, IsRegisteredAndHandlesUse) {
	ASSERT_NE(script, nullptr);
	ASSERT_NE(script, CppScripts::GetInvalidScript());
	EXPECT_NE(dynamic_cast<DLUVanityZoneTransfer*>(script), nullptr);
	EXPECT_TRUE(object->GetComponent<ScriptComponent>()->HandlesMessage(MessageType::Game::REQUEST_USE));
}

TEST_F(DLUVanityZoneTransferTests, ReadsTheZoneFromItsConfig) {
	EXPECT_EQ(DLUVanityZoneTransfer::GetTransferZone(*object), 0u);
	object->SetVar<std::u16string>(u"transferZoneID", u"1810");
	EXPECT_EQ(DLUVanityZoneTransfer::GetTransferZone(*object), 1810u);
	// zoneID, the key the alpha maps' signs used, comes first
	object->SetVar<std::u16string>(u"zoneID", u"3200");
	EXPECT_EQ(DLUVanityZoneTransfer::GetTransferZone(*object), 3200u);
}

TEST_F(DLUVanityZoneTransferTests, UseHoldsThePlayerThenSendsThemToTheZone) {
	object->SetVar<std::u16string>(u"zoneID", u"1810");
	object->SetVar<std::u16string>(u"spawnPoint", u"Headspace");
	Master().clear();
	const auto sent = PacketTestUtils::Capture([&] { Use(); });

	const auto ends = GameMessageTestUtils::SentGameMessages<GameMessages::TerminateInteraction>(sent);
	ASSERT_EQ(ends.size(), 1u);
	EXPECT_EQ(ends[0].target, PLAYER);
	EXPECT_EQ(ends[0].type, eTerminateType::FROM_INTERACTION);
	EXPECT_EQ(ends[0].terminator, OBJECT);
	const auto stuns = GameMessageTestUtils::SentGameMessages<GameMessages::SetStunned>(sent);
	ASSERT_EQ(stuns.size(), 1u);
	EXPECT_EQ(stuns[0].StateChangeType, eStateChangeType::PUSH);
	EXPECT_TRUE(Master().empty()); // not before the teleport plays

	object->Update(0.0f); // the timer starts
	object->Update(DLUVanityZoneTransfer::DefaultTransferDelay - 0.1f);
	EXPECT_TRUE(Master().empty());
	object->Update(0.2f);
	ASSERT_EQ(Master().size(), 1u);
	EXPECT_EQ(RequestedZone(Master()[0]), 1810u);
	EXPECT_EQ(character->GetTargetScene(), "Headspace");
}

TEST_F(DLUVanityZoneTransferTests, UseWithoutAZoneOnlyEndsTheUse) {
	Master().clear();
	const auto sent = PacketTestUtils::Capture([&] { Use(); });
	EXPECT_EQ(GameMessageTestUtils::SentGameMessages<GameMessages::TerminateInteraction>(sent).size(), 1u);
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessages<GameMessages::SetStunned>(sent).empty());
	object->Update(0.0f);
	object->Update(10.0f);
	EXPECT_TRUE(Master().empty());
}
