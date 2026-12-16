// An object's death on the server: what a smash or a kill does, in order (the die callbacks, Die to the object, its
// spawner told, the object destroyed now or after its death animation, the QB show-bricks spawners), what a player's
// death counts and how they come back.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "LevelProgressionComponent.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "Spawner.h"
#include "dZoneManager.h"
#include "GeneralUtils.h"
#include "StatisticID.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

class DeathSequenceTests : public GameDependenciesTest {
protected:
	static constexpr LOT CRATE = 16830;
	static constexpr LOT BRICKS = 16834;
	static constexpr LOT MOUNT_LOT = 16835;
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID MOUNT = 0x1000000000000040LL;

	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::vector<std::unique_ptr<SpawnerNode>> nodes;
	// What happened, in order
	std::vector<std::string> events;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Missions (id INTEGER, isMission INTEGER)",
			"LootMatrix (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER)",
			"LootTable (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER)",
			"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { 1, CRATE, BRICKS, MOUNT_LOT }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);

		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFFFFFFFFFELL); // the zone control, whom loot asks

		info.lot = 1;
		character = std::make_unique<Character>(1, nullptr);
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		player->AddComponent<LevelProgressionComponent>(-1);
		auto* const destroyable = player->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxHealth(10.0f);
		destroyable->SetHealth(10);
		destroyable->SetMaxImagination(10.0f);
		player->SetPlayerReadyForUpdates();
		Game::entityManager->_addEntity(player.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	Spawner* MakeSpawner(const LOT lot, const std::string& name, const std::vector<std::string>& groups = {}) {
		SpawnerInfo spawnerInfo{};
		spawnerInfo.templateID = lot;
		spawnerInfo.name = name;
		spawnerInfo.groups = groups;
		spawnerInfo.noAutoSpawn = true;
		// The spawner runs with the frames the tests step: inactive, it spawns only when a test asks it to
		spawnerInfo.activeOnLoad = false;
		spawnerInfo.nodes.push_back(nodes.emplace_back(std::make_unique<SpawnerNode>()).get());
		return Game::zoneManager->GetSpawner(Game::zoneManager->MakeSpawner(spawnerInfo));
	}

	// A crate from a spawner, with a destroyable component, that records its death
	Entity* SpawnCrate(Spawner& spawner, const bool smashable, const int32_t deathBehavior = 0) {
		auto* const crate = spawner.Spawn();
		EXPECT_NE(crate, nullptr);
		if (!crate) return nullptr;
		auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxHealth(1.0f);
		destroyable->SetHealth(1);
		destroyable->SetIsSmashable(smashable);
		destroyable->SetDeathBehavior(deathBehavior);
		Record(*crate);
		spawner.AddSpawnedEntityDieCallback([this] { events.push_back("spawner"); });
		return crate;
	}

	void Record(Entity& entity) {
		entity.AddDieCallback([this] { events.push_back("callback"); });
		entity.RegisterMsg(MessageType::Game::DIE, [this](GameMessages::GameMsg& msg) {
			const auto& die = static_cast<GameMessages::NetGameMsgEvent<GameMessages::Die>&>(msg);
			events.push_back("die " + std::to_string(die.msg.killerID) + " " + std::to_string(static_cast<int>(die.msg.killType)));
			return true;
		});
	}

	static bool Exists(const LWOOBJID id) { return Game::entityManager->GetEntity(id) != nullptr; }
	static void Frame(const float deltaTime) { Game::entityManager->UpdateEntities(deltaTime); }
	static uint64_t TimesSmashedOf(const Entity& entity) {
		const auto split = GeneralUtils::SplitString(entity.GetComponent<CharacterComponent>()->StatisticsToString(), ';');
		return std::stoull(split.at(StatisticID::TimesSmashed - 1));
	}
	uint64_t TimesSmashed() { return TimesSmashedOf(*player); }
};

// A smash runs the die callbacks, then Die to the object (the killer and how), then the spawner hears of it; a
// smashable object goes at once
TEST_F(DeathSequenceTests, ASmashRunsTheCallbacksThenDieThenTellsTheSpawner) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const crate = SpawnCrate(*spawner, true);
	ASSERT_NE(crate, nullptr);
	const auto id = crate->GetObjectID();
	crate->Smash(PLAYER);
	EXPECT_EQ(events, (std::vector<std::string>{ "callback", "die " + std::to_string(PLAYER) + " 0", "spawner" }));
	EXPECT_TRUE(crate->GetComponent<DestroyableComponent>()->GetIsDead());
	Frame(0.0f);
	EXPECT_FALSE(Exists(id));
}

// Dead is dead: a second smash does nothing, and the callbacks ran once
TEST_F(DeathSequenceTests, ASecondSmashDoesNothing) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const crate = SpawnCrate(*spawner, true);
	ASSERT_NE(crate, nullptr);
	crate->Smash(PLAYER);
	events.clear();
	crate->Smash(PLAYER);
	EXPECT_TRUE(events.empty());
}

// A kill (no smash) runs the same steps, silently by default, naming the murderer (eKillType: 0 violent, 1 silent)
TEST_F(DeathSequenceTests, AKillRunsTheSameStepsSilently) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const crate = SpawnCrate(*spawner, false);
	ASSERT_NE(crate, nullptr);
	const auto id = crate->GetObjectID();
	crate->Kill(player.get());
	EXPECT_EQ(events, (std::vector<std::string>{ "callback", "die " + std::to_string(PLAYER) + " 1", "spawner" }));
	// silent: no death animation to wait for
	Frame(0.0f);
	EXPECT_FALSE(Exists(id));
}

// Death behaviour 0 on an object that is not smashable: live waited 12 seconds for its death animation before
// destroying it; a smashable one or a silent death goes at once, as does another death behaviour
TEST_F(DeathSequenceTests, DeathBehaviourZeroWaitsTwelveSeconds) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const crate = SpawnCrate(*spawner, false, 0);
	ASSERT_NE(crate, nullptr);
	const auto id = crate->GetObjectID();
	crate->Smash(PLAYER);
	Frame(0.0f);
	EXPECT_TRUE(Exists(id));
	Frame(11.9f);
	EXPECT_TRUE(Exists(id));
	Frame(0.2f);
	EXPECT_FALSE(Exists(id));

	auto* const other = SpawnCrate(*MakeSpawner(CRATE, "Others"), false, 1);
	ASSERT_NE(other, nullptr);
	const auto otherId = other->GetObjectID();
	other->Smash(PLAYER);
	Frame(0.0f);
	EXPECT_FALSE(Exists(otherId));
}

// An object without a destroyable component dies the same way when smashed: Die (silent, naming the killer), its
// spawner told, gone at once
TEST_F(DeathSequenceTests, AnObjectWithoutADestroyableComponentDiesAtOnce) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const crate = spawner->Spawn();
	ASSERT_NE(crate, nullptr);
	Record(*crate);
	spawner->AddSpawnedEntityDieCallback([this] { events.push_back("spawner"); });
	const auto id = crate->GetObjectID();
	crate->Smash(PLAYER);
	EXPECT_EQ(events, (std::vector<std::string>{ "callback", "die " + std::to_string(PLAYER) + " 1", "spawner" }));
	Frame(0.0f);
	EXPECT_FALSE(Exists(id));
}

// Live never sent Die for an object without a destroyable component (no Die among 19,429 live Die messages went to
// one; quick build activators, Maelstrom samples and broken hydrants were only destroyed): its death stays on the
// server and the clients see it go. A smashable crate's smash does send Die.
TEST_F(DeathSequenceTests, AnObjectWithoutADestroyableComponentSendsNoDie) {
	auto* const spawner = MakeSpawner(CRATE, "Crates");
	auto* const bare = spawner->Spawn();
	ASSERT_NE(bare, nullptr);
	const auto bareId = bare->GetObjectID();
	const auto bareSent = Capture([&] { bare->Smash(PLAYER); });
	EXPECT_TRUE(SentGameMessages<GameMessages::Die>(bareSent).empty());
	Frame(0.0f);
	EXPECT_FALSE(Exists(bareId));

	auto* const crate = SpawnCrate(*spawner, true);
	ASSERT_NE(crate, nullptr);
	const auto crateSent = Capture([&] { crate->Smash(PLAYER); });
	const auto dies = SentGameMessages<GameMessages::Die>(crateSent);
	ASSERT_EQ(dies.size(), 1u);
	EXPECT_EQ(dies[0].target, crate->GetObjectID());
}

// grpNameQBShowBricks: the spawners of that name and of that group spawn when the object dies
TEST_F(DeathSequenceTests, TheShowBricksSpawnersSpawnOnDeath) {
	auto* const byName = MakeSpawner(BRICKS, "QBBricks");
	auto* const byGroup = MakeSpawner(BRICKS, "Other", { "QBBricks" });
	auto* const unrelated = MakeSpawner(BRICKS, "Unrelated");
	auto* const crate = SpawnCrate(*MakeSpawner(CRATE, "Crates"), true);
	ASSERT_NE(crate, nullptr);
	crate->SetVar<std::string>(u"grpNameQBShowBricks", "QBBricks");
	EXPECT_TRUE(byName->GetSpawnedObjectIDs().empty());
	crate->Smash(PLAYER);
	EXPECT_EQ(byName->GetSpawnedObjectIDs().size(), 1u);
	EXPECT_EQ(byGroup->GetSpawnedObjectIDs().size(), 1u);
	EXPECT_TRUE(unrelated->GetSpawnedObjectIDs().empty());
}

// A player's death counts in TimesSmashed and Die reaches them (naming the killer when it is in the world); the player
// stays in the world
TEST_F(DeathSequenceTests, APlayerDeathCountsAndThePlayerStays) {
	Record(*player);
	const auto before = TimesSmashed();
	player->Smash(PLAYER + 5);
	EXPECT_EQ(TimesSmashed(), before + 1);
	EXPECT_EQ(events, (std::vector<std::string>{ "callback", "die 0 0" }));
	Frame(0.0f);
	EXPECT_TRUE(Exists(PLAYER));
	EXPECT_TRUE(player->GetComponent<DestroyableComponent>()->GetIsDead());
}

// A player that is not ready for updates yet (still loading) is not smashed or killed
TEST_F(DeathSequenceTests, APlayerStillLoadingDoesNotDie) {
	info.lot = 1;
	Character loadingCharacter(2, nullptr);
	Entity loading(PLAYER + 2, info);
	loading.SetCharacter(&loadingCharacter);
	loading.AddComponent<CharacterComponent>(-1, &loadingCharacter, ClientAddress())->InitializeStatisticsFromString("");
	loading.AddComponent<DestroyableComponent>(-1)->SetHealth(1);
	Record(loading);
	loading.Smash(PLAYER);
	loading.Kill(player.get());
	EXPECT_TRUE(events.empty());
	EXPECT_FALSE(loading.GetComponent<DestroyableComponent>()->GetIsDead());
	EXPECT_EQ(TimesSmashedOf(loading), 0u);
	loading.SetCharacter(nullptr);
}

// A smashed player on a mount gets off it: the mount is let go and told to throw them off
TEST_F(DeathSequenceTests, ASmashedPlayerIsDismounted) {
	auto* const possessor = player->AddComponent<PossessorComponent>(-1);
	info.lot = MOUNT_LOT;
	Entity mount(MOUNT, info);
	auto* const possessable = mount.AddComponent<PossessableComponent>(-1);
	Game::entityManager->_addEntity(&mount);
	possessable->SetPossessor(PLAYER);
	possessor->SetPossessable(MOUNT);

	player->Smash(PLAYER + 5);
	EXPECT_EQ(possessable->GetPossessor(), LWOOBJID_EMPTY);
	EXPECT_TRUE(possessor->GetIsDismounting());
	Game::entityManager->_removeEntity(MOUNT);
}

// A dead player asking to come back is resurrected: Resurrect to everyone, and after the respawn animation (3.667 s and
// half a second) they are alive with 4 health and 6 imagination below level 45
TEST_F(DeathSequenceTests, ResurrectBringsADeadPlayerBack) {
	player->Smash(PLAYER + 5);
	auto* const destroyable = player->GetComponent<DestroyableComponent>();
	ASSERT_TRUE(destroyable->GetIsDead());

	GameMessages::RequestResurrect request;
	request.target = PLAYER;
	GameMessages::NetGameMsgEvent<GameMessages::RequestResurrect> event(request);
	event.sysAddr = ClientAddress();
	event.sender = player.get();
	const auto sent = Capture([&] { player->HandleMsg(event); });
	const auto resurrects = SentGameMessages<GameMessages::Resurrect>(sent);
	ASSERT_EQ(resurrects.size(), 1u);
	EXPECT_EQ(resurrects[0].target, PLAYER);
	EXPECT_FALSE(resurrects[0].bRezImmediately);
	EXPECT_TRUE(destroyable->GetIsResurrecting());

	Frame(0.0f); // the timer starts with the next update
	Frame(4.0f);
	EXPECT_TRUE(destroyable->GetIsDead());
	Frame(0.2f);
	EXPECT_FALSE(destroyable->GetIsDead());
	EXPECT_FALSE(destroyable->GetIsResurrecting());
	EXPECT_EQ(destroyable->GetHealth(), 4);
	EXPECT_EQ(destroyable->GetImagination(), 6);
}

// The possessor hears its death (Die): a player killed by damage on a mount gets off it too, not only a smash
TEST_F(DeathSequenceTests, APlayerKilledOnAMountIsDismounted) {
	auto* const possessor = player->AddComponent<PossessorComponent>(-1);
	info.lot = MOUNT_LOT;
	Entity mount(MOUNT, info);
	auto* const possessable = mount.AddComponent<PossessableComponent>(-1);
	Game::entityManager->_addEntity(&mount);
	possessable->SetPossessor(PLAYER);
	possessor->SetPossessable(MOUNT);

	player->GetComponent<DestroyableComponent>()->Damage(100, PLAYER + 5, 0);
	EXPECT_TRUE(player->GetComponent<DestroyableComponent>()->GetIsDead());
	EXPECT_EQ(possessable->GetPossessor(), LWOOBJID_EMPTY);
	EXPECT_TRUE(possessor->GetIsDismounting());
	Game::entityManager->_removeEntity(MOUNT);
}

// grpNameQBShowBricks is the destroyable's (only the client's destroyable reads it): an object without one shows no
// bricks when it dies
TEST_F(DeathSequenceTests, AnObjectWithoutADestroyableComponentShowsNoBricks) {
	auto* const bricks = MakeSpawner(BRICKS, "QBBricks");
	auto* const crate = MakeSpawner(CRATE, "Crates")->Spawn();
	ASSERT_NE(crate, nullptr);
	crate->SetVar<std::string>(u"grpNameQBShowBricks", "QBBricks");
	crate->Smash(PLAYER);
	EXPECT_TRUE(bricks->GetSpawnedObjectIDs().empty());
}
