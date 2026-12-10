#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Spawner.h"
#include "TeamManager.h"
#include "TeamsComponent.h"
#include "dZoneManager.h"
#include "dpEntity.h"
#include "dpShapeSphere.h"
#include "02_server/Objects/NjSpinnerServer.h"
#include "02_server/Minigame/General/MinigameTreasureChestServer.h"

#include <gtest/gtest.h>

#include <memory>

// The Ninjago spinners (L_NJ_SPINNER_SERVER), their proximity cylinders, and the treasure chest
// (L_MINIGAME_TREASURE_CHEST_SERVER)
class NjSpinnerTests : public GameDependenciesTest {
protected:
	static constexpr LOT EnemyLot = 16836;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { 176, EnemyLot, static_cast<LOT>(info.lot) }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
	}

	void TearDown() override { TearDownDependencies(); }

	// A sphere of radius 1 at pos touches the cylinder
	static bool Touches(dpEntity& cylinder, const NiPoint3& pos) {
		dpEntity sphere(2, 1.0f, false);
		sphere.SetPosition(pos);
		return cylinder.GetShape()->IsColliding(sphere.GetShape()) && sphere.GetShape()->IsColliding(cylinder.GetShape());
	}

	std::vector<std::unique_ptr<SpawnerNode>> m_Nodes;
};

// The blade spinner's damage cylinder (radius 8, height -4, offset -2) reaches from 6 to 2 below the spinner
TEST_F(NjSpinnerTests, TheDamageCylinderIsBelowTheSpinner) {
	std::unique_ptr<dpEntity> cylinder(dpEntity::NewCylinder(1, 8.0f, -4.0f, -2.0f));
	cylinder->SetPosition(NiPoint3(0.0f, 10.0f, 0.0f));
	EXPECT_TRUE(Touches(*cylinder, NiPoint3(0.0f, 6.0f, 0.0f)));
	EXPECT_TRUE(Touches(*cylinder, NiPoint3(8.5f, 6.0f, 0.0f)));
	EXPECT_TRUE(Touches(*cylinder, NiPoint3(0.0f, 3.2f, 0.0f)));
	// At the spinner's own height, above the cylinder
	EXPECT_FALSE(Touches(*cylinder, NiPoint3(0.0f, 10.0f, 0.0f)));
	// Within a sphere of 8 but out of the cylinder's reach
	EXPECT_FALSE(Touches(*cylinder, NiPoint3(6.0f, 8.9f, 6.0f)));
	EXPECT_FALSE(Touches(*cylinder, NiPoint3(9.5f, 6.0f, 0.0f)));
}

// The object that died is no longer the spawner's when its listeners hear of it
TEST_F(NjSpinnerTests, ASpawnerListenerSeesTheDeadObjectGone) {
	SpawnerInfo spawnerInfo{};
	spawnerInfo.templateID = EnemyLot;
	spawnerInfo.nodes.push_back(m_Nodes.emplace_back(std::make_unique<SpawnerNode>()).get());
	auto* const spawner = Game::zoneManager->GetSpawner(Game::zoneManager->MakeSpawner(spawnerInfo));
	ASSERT_NE(spawner, nullptr);
	auto* const enemy = spawner->Spawn();
	ASSERT_NE(enemy, nullptr);
	size_t leftWhenHeard = 99;
	spawner->AddSpawnedEntityDieCallback([&]() { leftWhenHeard = spawner->GetSpawnedObjectIDs().size(); });
	spawner->NotifyOfEntityDeath(enemy->GetObjectID());
	EXPECT_EQ(leftWhenHeard, 0u);
}

// A spawn spinner that is up activates its networks; when what they spawned is dead the network is reset (so it
// spawns again the next time) and the spinner goes down
TEST_F(NjSpinnerTests, ASpawnSpinnerResetsItsNetworkWhenItsEnemiesAreDead) {
	SpawnerInfo spawnerInfo{};
	spawnerInfo.templateID = EnemyLot;
	spawnerInfo.name = "SpinnerEnemies";
	spawnerInfo.maxToSpawn = 1;
	spawnerInfo.nodes.push_back(m_Nodes.emplace_back(std::make_unique<SpawnerNode>()).get());
	auto* const spawner = Game::zoneManager->GetSpawner(Game::zoneManager->MakeSpawner(spawnerInfo));
	ASSERT_NE(spawner, nullptr);
	spawner->Deactivate();

	auto spinnerInfo = info;
	spinnerInfo.settings.Insert<std::u16string>(u"spawnNw1", u"SpinnerEnemies");
	auto* const spinner = Game::entityManager->CreateEntity(spinnerInfo, nullptr, nullptr, false, 288300744895900300);
	spinner->SetVar<std::u16string>(u"type", u"elevator");
	spinner->SetVar<int32_t>(u"stoppedNode", 1);
	spinner->SetVar<bool>(u"bActive", true);
	NjSpinnerServer script;
	script.OnWaypointReached(spinner, 1);
	EXPECT_EQ(spinner->GetVar<int32_t>(u"TotalSpawnedAlive"), 1);

	auto* const enemy = spawner->Spawn();
	ASSERT_NE(enemy, nullptr);
	EXPECT_EQ(spawner->GetAmountSpawned(), 1);
	spawner->NotifyOfEntityDeath(enemy->GetObjectID());

	EXPECT_EQ(spawner->GetAmountSpawned(), 0);
	EXPECT_EQ(spinner->GetVar<int32_t>(u"TotalSpawnedAlive"), 0);
	EXPECT_FALSE(spinner->GetVar<bool>(u"bActive"));
	EXPECT_EQ(spinner->GetVar<int32_t>(u"stoppedNode"), 0);
}

// The chest's rewards go to the user's team in this world, for the team's size; alone, to the user for 1
TEST_F(NjSpinnerTests, TheChestRewardsTheWholeTeam) {
	auto* const user = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900310);
	auto* const teammate = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900311);
	user->AddComponent<TeamsComponent>(-1);
	teammate->AddComponent<TeamsComponent>(-1);
	MinigameTreasureChestServer chest;
	EXPECT_EQ(chest.CalculateActivityRating(user, user->GetObjectID()), 1u);
	EXPECT_EQ(MinigameTreasureChestServer::Rewarded(user), std::vector<Entity*>{ user });

	constexpr LWOOBJID teamID = 77;
	TeamManager::Instance()->UpdateTeam(teamID, 0, { user->GetObjectID(), teammate->GetObjectID(), 288300744895900399 });
	EXPECT_EQ(chest.CalculateActivityRating(user, user->GetObjectID()), 3u);
	const auto rewarded = MinigameTreasureChestServer::Rewarded(user);
	EXPECT_EQ(rewarded, (std::vector<Entity*>{ user, teammate }));
	TeamManager::Instance()->DeleteTeam(teamID);
}
