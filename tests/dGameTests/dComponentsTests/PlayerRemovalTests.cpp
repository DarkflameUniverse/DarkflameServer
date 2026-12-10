// A player leaving the world (a disconnect or a zone change): what they were doing here ends before they are saved,
// the world's objects hear them go, and their object is destroyed.
#include "GameDependencies.h"

#include "BehaviorContext.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "LevelProgressionComponent.h"
#include "MiniGameControlComponent.h"
#include "MissionComponent.h"
#include "PlayerManager.h"
#include "QuickBuildComponent.h"
#include "ScriptMessages.h"
#include "ScriptedActivityComponent.h"
#include "SkillComponent.h"
#include "User.h"
#include "eQuickBuildState.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <tinyxml2.h>

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	// The saves, in order
	class RemovalDatabase : public TestSQLDatabase {
	public:
		std::vector<std::string> saves;
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ "<obj v=\"1\"><char cc=\"0\"/><inv><bag/><items/></inv></obj>", 1 }; }
		bool SaveCharacterXml(const LWOOBJID, const std::string_view xml, const uint64_t) override {
			saves.emplace_back(xml);
			return true;
		}
	};

	// How many of `lot` a saved character xml holds
	uint32_t SavedCount(const std::string& xml, const LOT lot) {
		tinyxml2::XMLDocument doc;
		if (doc.Parse(xml.c_str(), xml.size()) != tinyxml2::XML_SUCCESS) return 0;
		uint32_t count = 0;
		const auto* const inv = doc.FirstChildElement("obj") ? doc.FirstChildElement("obj")->FirstChildElement("inv") : nullptr;
		const auto* const bags = inv ? inv->FirstChildElement("items") : nullptr;
		for (const auto* bag = bags ? bags->FirstChildElement("in") : nullptr; bag; bag = bag->NextSiblingElement("in")) {
			for (const auto* item = bag->FirstChildElement("i"); item; item = item->NextSiblingElement("i")) {
				if (item->IntAttribute("l") == lot) count += item->UnsignedAttribute("c");
			}
		}
		return count;
	}
}

class PlayerRemovalTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID ZONE_CONTROL = 0x3FFF'FFFFFFFELL;
	static constexpr LWOOBJID ACTIVITY = 0x0000400000000300LL;
	static constexpr LWOOBJID PEDESTAL = 0x0000400000000301LL;
	static constexpr LOT BRICK = 6194;
	static constexpr int32_t PRECONDITION = 90099; // have 5 of BRICK

	RemovalDatabase* database{};
	std::unique_ptr<User> user;
	Entity* player{};
	LWOOBJID playerID{};
	Entity* zoneControl{};
	Entity* activity{};

	// What each object heard of the player leaving: who heard, whether the player was still listed as in the world
	// then, and their minigame team then
	struct Heard {
		LWOOBJID listener;
		LWOOBJID player;
		bool stillListed;
		uint32_t minigameTeam;
	};
	std::vector<Heard> heard;

	void SetUp() override {
		SetUpDependencies();
		database = new RemovalDatabase();
		Database::_setDatabase(database);
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Missions (id INTEGER, isMission INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			"Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (" + std::to_string(PRECONDITION) + ", 2, '6194', 5, 255);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { 1, 998, 999, 8551 }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		RegisterLot(BRICK);

		zoneControl = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, ZONE_CONTROL);
		// The zone script hears before the minigame: its script component is made first (the client's load order)
		Listen(*zoneControl);
		zoneControl->AddComponent<MiniGameControlComponent>(0);
		auto activityInfo = info;
		activityInfo.lot = 998;
		activity = Game::entityManager->CreateEntity(activityInfo, nullptr, nullptr, false, ACTIVITY);
		activity->AddComponent<ScriptedActivityComponent>(-1);
		Listen(*activity);

		user = std::make_unique<User>(ClientAddress(), "player", "key");
		player = MakePlayer(*user, 1);
		playerID = player->GetObjectID();
	}

	void TearDown() override {
		for (auto& c : characters) if (c) c->SetEntity(nullptr);
		if (auto* const stillHere = Game::entityManager->GetEntity(playerID)) {
			PlayerManager::RemovePlayer(stillHere);
			Game::entityManager->_removeEntity(playerID);
			stillHere->SetCharacter(nullptr);
			delete stillHere;
		}
		characters.clear();
		user.reset();
		TearDownDependencies();
	}

	std::vector<std::unique_ptr<Character>> characters;

	// A player in the world as a login makes one: listed, with what a quickbuild's precondition check looks at
	Entity* MakePlayer(User& owner, const uint32_t characterId) {
		auto& character = characters.emplace_back(std::make_unique<Character>(characterId, &owner));
		character->UpdateFromDatabase();
		auto playerInfo = info;
		playerInfo.lot = 1;
		auto* const entity = new Entity(character->GetObjectID(), playerInfo);
		entity->SetCharacter(character.get());
		character->SetEntity(entity);
		entity->AddComponent<InventoryComponent>(-1);
		entity->AddComponent<MissionComponent>(-1);
		entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		entity->AddComponent<DestroyableComponent>(-1);
		entity->AddComponent<LevelProgressionComponent>(-1);
		entity->AddComponent<SkillComponent>(-1);
		Game::entityManager->_addEntity(entity);
		PlayerManager::AddPlayer(entity);
		return entity;
	}

	void Listen(Entity& listener) {
		listener.RegisterMsg(MessageType::Game::PLAYER_EXIT, [this, &listener](GameMessages::GameMsg& msg) {
			const auto& exit = static_cast<GameMessages::PlayerExit&>(msg);
			const auto id = exit.player ? exit.player->GetObjectID() : LWOOBJID_EMPTY;
			const auto& all = PlayerManager::GetAllPlayers();
			const bool listed = std::ranges::find(all, exit.player) != all.end();
			heard.push_back({ listener.GetObjectID(), id, listed, MiniGameControlComponent::GetZoneTeam(id) });
			return true;
		});
	}

	static void RegisterLot(const LOT lot) {
		const auto componentID = static_cast<uint32_t>(96000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 999;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	// What WorldServer does when the player's connection closes, then the end of the frame that deletes them
	void Leave(const bool save) {
		PlayerManager::LeaveWorld(*player, save);
		Game::entityManager->UpdateEntities(0.0f);
		player = nullptr;
	}
};

// A quickbuild the player was building is cancelled and gives back the items it took, before they are saved
TEST_F(PlayerRemovalTests, TheirQuickBuildGivesTheItemsBackBeforeTheSave) {
	auto* const inventory = player->GetComponent<InventoryComponent>();
	inventory->AddItem(BRICK, 7, eLootSourceType::NONE);
	auto pedestalInfo = info;
	pedestalInfo.lot = 8551;
	Entity pedestal(PEDESTAL, pedestalInfo);
	pedestal.SetCheckPrecondition(u"90099");
	auto* const quickBuild = pedestal.AddComponent<QuickBuildComponent>(-1);
	quickBuild->SetResetTime(20.0f);
	quickBuild->SetCompleteTime(10.0f);
	Game::entityManager->_addEntity(&pedestal);
	{ GameMessages::RequestUseEvent use(GameMessages::RequestUse{}, *player); quickBuild->OnRequestUse(use); }
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::BUILDING);
	ASSERT_EQ(inventory->GetLotCount(BRICK), 2u);

	PlayerManager::LeaveWorld(*player, true);
	EXPECT_NE(quickBuild->GetState(), eQuickBuildState::BUILDING);
	ASSERT_FALSE(database->saves.empty());
	EXPECT_EQ(SavedCount(database->saves.front(), BRICK), 7u);
	Game::entityManager->UpdateEntities(0.0f);
	player = nullptr;
	// every save after it has them too
	for (const auto& save : database->saves) EXPECT_EQ(SavedCount(save, BRICK), 7u);
	Game::entityManager->_removeEntity(PEDESTAL);
}

// A player moved to another instance was saved when sent: leaving saves nothing until the object is deleted
TEST_F(PlayerRemovalTests, LeavingWithoutASaveSavesOnlyAtTheDelete) {
	PlayerManager::LeaveWorld(*player, false);
	EXPECT_TRUE(database->saves.empty());
	EXPECT_NE(Game::entityManager->GetEntity(playerID), nullptr); // gone at the end of the frame
	Game::entityManager->UpdateEntities(0.0f);
	player = nullptr;
	EXPECT_EQ(Game::entityManager->GetEntity(playerID), nullptr);
	EXPECT_EQ(database->saves.size(), 1u);
}

// Leaving saves, and deleting the object saves again
TEST_F(PlayerRemovalTests, LeavingSavesAndTheDeleteSavesAgain) {
	PlayerManager::LeaveWorld(*player, true);
	EXPECT_EQ(database->saves.size(), 1u);
	Game::entityManager->UpdateEntities(0.0f);
	player = nullptr;
	EXPECT_EQ(database->saves.size(), 2u);
}

// The skills in flight are dropped when the player leaves
TEST_F(PlayerRemovalTests, TheirSkillsAreReset) {
	auto* const skill = player->GetComponent<SkillComponent>();
	BehaviorContext context(playerID);
	skill->RegisterPlayerProjectile(0x0000400000000400LL, &context, BehaviorBranchContext{}, 0);
	ASSERT_EQ(skill->GetManagedProjectileCount(), 1u);
	PlayerManager::LeaveWorld(*player, true);
	EXPECT_EQ(skill->GetManagedProjectileCount(), 0u);
	Game::entityManager->UpdateEntities(0.0f);
	player = nullptr;
}

// The zone control object and every scripted activity hear the player leave once, when the player is no longer listed
// as in the world
TEST_F(PlayerRemovalTests, TheZoneAndEveryActivityHearThePlayerLeaveOnce) {
	// the zone control object being a scripted activity too hears it once
	zoneControl->AddComponent<ScriptedActivityComponent>(-1);
	Leave(true);
	ASSERT_EQ(heard.size(), 2u);
	EXPECT_EQ(heard[0].listener, ZONE_CONTROL);
	EXPECT_EQ(heard[1].listener, ACTIVITY);
	for (const auto& h : heard) {
		EXPECT_EQ(h.player, playerID);
		EXPECT_FALSE(h.stillListed);
	}
	EXPECT_EQ(PlayerManager::GetPlayer(playerID), nullptr);
}

// The player leaves the minigame's team after the zone control object has heard them leave
TEST_F(PlayerRemovalTests, TheMinigameTeamIsLeftAfterTheZoneHeardIt) {
	auto* const minigame = zoneControl->GetComponent<MiniGameControlComponent>();
	minigame->SetParameters(2, 2);
	minigame->SetPlayerTeam(playerID, 1);
	Leave(true);
	ASSERT_FALSE(heard.empty());
	EXPECT_EQ(heard[0].listener, ZONE_CONTROL);
	EXPECT_EQ(heard[0].minigameTeam, 1u);
	EXPECT_EQ(minigame->GetPlayerTeam(playerID), 0u);
}
