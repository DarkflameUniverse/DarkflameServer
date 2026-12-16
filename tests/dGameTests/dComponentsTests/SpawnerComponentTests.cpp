#include "GameDependencies.h"

#include "CDClientManager.h"
#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "Spawner.h"
#include "SpawnerComponent.h"
#include "SpawnerMessages.h"
#include "dZoneManager.h"

#include <gtest/gtest.h>

// A spawner object's SpawnerComponent owns its spawner; the zone manager only indexes it.
class SpawnerComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		// The entity's own LOT has no components, so it doesn't look anything up in a database
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	}

	void TearDown() override { TearDownDependencies(); }

	static SpawnerInfo InactiveSpawner(const LWOOBJID id) {
		SpawnerInfo spawnerInfo{};
		spawnerInfo.spawnerID = id;
		spawnerInfo.activeOnLoad = false;
		return spawnerInfo;
	}
};

TEST_F(SpawnerComponentTests, TheZoneManagerFindsTheComponentsSpawner) {
	constexpr LWOOBJID id = 1234;
	auto entity = std::make_unique<Entity>(id, info);
	auto* const spawnerComponent = entity->AddComponent<SpawnerComponent>(-1);
	auto spawner = std::make_unique<Spawner>(InactiveSpawner(id));
	auto* const spawnerPtr = spawner.get();
	spawnerComponent->SetSpawner(std::move(spawner));
	Game::zoneManager->AddSpawner(id, spawnerPtr);

	EXPECT_EQ(spawnerComponent->GetSpawner(), spawnerPtr);
	EXPECT_EQ(Game::zoneManager->GetSpawner(id), spawnerPtr);
}

TEST_F(SpawnerComponentTests, TheSpawnerGoesWithItsObject) {
	constexpr LWOOBJID id = 1235;
	auto entity = std::make_unique<Entity>(id, info);
	auto* const spawnerComponent = entity->AddComponent<SpawnerComponent>(-1);
	auto spawner = std::make_unique<Spawner>(InactiveSpawner(id));
	Game::zoneManager->AddSpawner(id, spawner.get());
	spawnerComponent->SetSpawner(std::move(spawner));

	entity.reset();

	EXPECT_EQ(Game::zoneManager->GetSpawner(id), nullptr);
}

// SpawnerSpawnNewAtIndex: spawns at that node even when the spawner is inactive or full, and the object's node index
// is known (a SpawnedObjectLoaded's spawnNode)
TEST_F(SpawnerComponentTests, SpawnAtIndexSpawnsAtThatNode) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto spawnerInfo = InactiveSpawner(4321);
	spawnerInfo.templateID = info.lot;
	spawnerInfo.amountMaintained = 0;
	SpawnerNode first;
	first.position = NiPoint3(1.0f, 0.0f, 0.0f);
	SpawnerNode second;
	second.position = NiPoint3(2.0f, 0.0f, 0.0f);
	spawnerInfo.nodes = { &first, &second };
	Spawner spawner(spawnerInfo);
	EXPECT_EQ(spawner.SpawnAtIndex(2), nullptr);
	auto* const spawned = spawner.SpawnAtIndex(1);
	ASSERT_NE(spawned, nullptr);
	// (no physics: the position it was made at)
	EXPECT_EQ(spawned->GetDefaultPosition(), second.position);
	EXPECT_EQ(spawner.GetNodeIndex(spawned->GetObjectID()), 1);
	EXPECT_EQ(spawner.GetNodeIndex(1), -1);
}

// The spawner game messages sent to a spawner object reach its spawner
TEST_F(SpawnerComponentTests, TheSpawnerAnswersItsMessages) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	constexpr LWOOBJID id = 4322;
	auto spawnerInfo = InactiveSpawner(id);
	spawnerInfo.templateID = info.lot;
	spawnerInfo.amountMaintained = 0;
	spawnerInfo.respawnTime = 5.0f;
	SpawnerNode first;
	first.position = NiPoint3(1.0f, 0.0f, 0.0f);
	SpawnerNode second;
	second.position = NiPoint3(2.0f, 0.0f, 0.0f);
	second.rotation = NiQuaternion(0.0f, 1.0f, 0.0f, 0.0f);
	spawnerInfo.nodes = { &first, &second };
	auto entity = std::make_unique<Entity>(id, info);
	entity->AddComponent<SpawnerComponent>(-1)->SetSpawner(std::make_unique<Spawner>(spawnerInfo));

	GameMessages::SpawnerIsActive isActive;
	EXPECT_TRUE(entity->HandleMsg(isActive));
	EXPECT_FALSE(isActive.bActive);
	GameMessages::SpawnerActivate activate;
	EXPECT_TRUE(entity->HandleMsg(activate));
	EXPECT_FALSE(activate.bSpawnerWasAlreadyActive);
	EXPECT_TRUE(entity->HandleMsg(isActive));
	EXPECT_TRUE(isActive.bActive);
	EXPECT_TRUE(entity->HandleMsg(activate));
	EXPECT_TRUE(activate.bSpawnerWasAlreadyActive);
	GameMessages::SpawnerDeactivate deactivate;
	EXPECT_TRUE(entity->HandleMsg(deactivate));
	EXPECT_TRUE(entity->HandleMsg(isActive));
	EXPECT_FALSE(isActive.bActive);

	GameMessages::SpawnerSetNumToMaintain setNum;
	setNum.uiNum = 3;
	entity->HandleMsg(setNum);
	GameMessages::SpawnerGetNumToMaintain getNum;
	entity->HandleMsg(getNum);
	EXPECT_EQ(getNum.uiNum, 3u);
	GameMessages::SpawnerSetMaxToSpawn setMax;
	setMax.iNum = 7;
	entity->HandleMsg(setMax);
	GameMessages::SpawnerGetMaxToSpawn getMax;
	entity->HandleMsg(getMax);
	EXPECT_EQ(getMax.iNum, 7);
	GameMessages::SpawnerGetRespawnTime getTime;
	entity->HandleMsg(getTime);
	EXPECT_EQ(getTime.fTime, 5.0f);
	GameMessages::SpawnerSetRespawnTime setTime;
	setTime.fTime = 2.5f;
	entity->HandleMsg(setTime);
	entity->HandleMsg(getTime);
	EXPECT_EQ(getTime.fTime, 2.5f);
	GameMessages::SpawnerGetNumNodes numNodes;
	entity->HandleMsg(numNodes);
	EXPECT_EQ(numNodes.uiNum, 2u);
	GameMessages::SpawnerSetSpawnTemplateID setTemplate;
	setTemplate.iObjTemplate = 1234;
	entity->HandleMsg(setTemplate);
	GameMessages::SpawnerGetSpawnTemplateID getTemplate;
	entity->HandleMsg(getTemplate);
	EXPECT_EQ(getTemplate.iObjTemplate, 1234);
	setTemplate.iObjTemplate = info.lot;
	entity->HandleMsg(setTemplate);

	GameMessages::GetPositionOfSpawner position;
	entity->HandleMsg(position);
	EXPECT_EQ(position.pos, first.position);
	position.nodeID = 1;
	entity->HandleMsg(position);
	EXPECT_EQ(position.pos, second.position);
	GameMessages::GetRotationOfSpawner rotation;
	rotation.nodeID = 1;
	entity->HandleMsg(rotation);
	EXPECT_EQ(rotation.w, 0.0f);
	EXPECT_EQ(rotation.x, 1.0f);

	// SpawnerSpawnNewAtIndex spawns even while inactive; the counts follow
	GameMessages::SpawnerSpawnNewAtIndex spawnAt;
	spawnAt.spawnLocIndex = 1;
	EXPECT_TRUE(entity->HandleMsg(spawnAt));
	GameMessages::SpawnerGetTotalSpawned total;
	GameMessages::SpawnerGetCurrentSpawned current;
	GameMessages::SpawnerGetAllObjectIDsSpawned all;
	entity->HandleMsg(total);
	entity->HandleMsg(current);
	entity->HandleMsg(all);
	EXPECT_EQ(total.iSpawned, 1);
	EXPECT_EQ(current.iSpawned, 1);
	ASSERT_EQ(all.objects.size(), 1u);

	GameMessages::NotifySpawnerOfDeath death;
	death.objectID = all.objects[0];
	EXPECT_TRUE(entity->HandleMsg(death));
	entity->HandleMsg(total);
	entity->HandleMsg(current);
	EXPECT_EQ(total.iSpawned, 1);
	EXPECT_EQ(current.iSpawned, 0);

	// A reset reports how many it had and starts the count over
	entity->HandleMsg(spawnAt);
	GameMessages::SpawnerReset reset;
	EXPECT_TRUE(entity->HandleMsg(reset));
	EXPECT_EQ(reset.bSpawnerResetCount, 1u);
	entity->HandleMsg(total);
	EXPECT_EQ(total.iSpawned, 0);
}

// An object with no spawner leaves the messages unhandled
TEST_F(SpawnerComponentTests, NoSpawnerNoAnswer) {
	auto entity = std::make_unique<Entity>(4323, info);
	entity->AddComponent<SpawnerComponent>(-1);
	GameMessages::SpawnerIsActive isActive;
	EXPECT_FALSE(entity->HandleMsg(isActive));
}

// A level's GetSpawnerByName: the zone indexes spawner objects by name, in object ID order
TEST_F(SpawnerComponentTests, TheZoneFindsSpawnersByName) {
	auto infoA = InactiveSpawner(20);
	infoA.name = "net";
	infoA.groups = { "grp" };
	auto infoB = InactiveSpawner(10);
	infoB.name = "net";
	auto infoC = InactiveSpawner(30);
	infoC.name = "other";
	infoC.groups = { "grp" };
	Spawner a(infoA), b(infoB), c(infoC);
	Game::zoneManager->AddSpawner(20, &a);
	Game::zoneManager->AddSpawner(10, &b);
	Game::zoneManager->AddSpawner(30, &c);

	EXPECT_EQ(Game::zoneManager->GetSpawnerIDsByName("net"), (std::vector<LWOOBJID>{ 10, 20 }));
	EXPECT_EQ(Game::zoneManager->GetSpawnersByName("net"), (std::vector<Spawner*>{ &b, &a }));
	EXPECT_EQ(Game::zoneManager->GetSpawnerIDsInGroup("grp"), (std::vector<LWOOBJID>{ 20, 30 }));
	EXPECT_TRUE(Game::zoneManager->GetSpawnerIDsByName("none").empty());

	Game::zoneManager->ForgetSpawner(10, &b);
	EXPECT_EQ(Game::zoneManager->GetSpawnerIDsByName("net"), (std::vector<LWOOBJID>{ 20 }));
	Game::zoneManager->ForgetSpawner(20, &a);
	Game::zoneManager->ForgetSpawner(30, &c);
}

// A spawned object knows its spawner object and node: the spawner hears it loaded (SpawnedObjectLoaded) and of its
// death (NotifySpawnerOfDeath), and the object answers GetSpawnedObjectSpawnerInfo
TEST_F(SpawnerComponentTests, ASpawnedObjectTalksToItsSpawner) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto spawnerInfo = InactiveSpawner(4400);
	spawnerInfo.templateID = info.lot;
	spawnerInfo.amountMaintained = 0;
	spawnerInfo.isNetwork = true;
	auto* const first = new SpawnerNode();
	auto* const second = new SpawnerNode();
	second->nodeID = 1;
	spawnerInfo.nodes = { first, second };
	const auto spawnerID = Game::zoneManager->MakeSpawner(spawnerInfo);
	auto* const spawnerObject = Game::entityManager->GetEntity(spawnerID);
	ASSERT_NE(spawnerObject, nullptr);

	std::vector<GameMessages::SpawnedObjectLoaded> loaded;
	spawnerObject->RegisterMsg(MessageType::Game::SPAWNED_OBJECT_LOADED, [&loaded](GameMessages::GameMsg& msg) {
		loaded.push_back(static_cast<GameMessages::SpawnedObjectLoaded&>(msg));
		return true;
	});

	GameMessages::SpawnerSpawnNewAtIndex spawnAt;
	spawnAt.spawnLocIndex = 1;
	EXPECT_TRUE(spawnAt.Send(spawnerID));
	ASSERT_EQ(loaded.size(), 1u);
	EXPECT_EQ(loaded[0].templateID, info.lot);
	EXPECT_EQ(loaded[0].spawnNode, 1);
	auto* const spawned = Game::entityManager->GetEntity(loaded[0].objectID);
	ASSERT_NE(spawned, nullptr);

	GameMessages::GetSpawnedObjectSpawnerInfo spawnerOf;
	EXPECT_TRUE(spawnerOf.Send(spawned->GetObjectID()));
	EXPECT_EQ(spawnerOf.spawnerID, spawnerID);
	EXPECT_EQ(spawnerOf.spawnerNodeIndex, 1);

	spawned->Kill();
	GameMessages::SpawnerGetCurrentSpawned current;
	EXPECT_TRUE(current.Send(spawnerID));
	EXPECT_EQ(current.iSpawned, 0);
	GameMessages::SpawnerGetTotalSpawned total;
	total.Send(spawnerID);
	EXPECT_EQ(total.iSpawned, 1);

	Game::zoneManager->RemoveSpawner(spawnerID);
}

// The spawner object runs its spawner in its own update: the first frame fills it, a killed object comes back after
// the respawn time (the same frames as when the zone ran its spawners), and the object never sleeps
TEST_F(SpawnerComponentTests, TheSpawnerRunsWithItsObject) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	SpawnerInfo spawnerInfo{};
	spawnerInfo.spawnerID = 4500;
	spawnerInfo.templateID = info.lot;
	spawnerInfo.amountMaintained = 1;
	spawnerInfo.respawnTime = 2.0f;
	auto* const node = new SpawnerNode();
	spawnerInfo.nodes = { node };
	const auto spawnerID = Game::zoneManager->MakeSpawner(spawnerInfo);
	auto* const spawnerObject = Game::entityManager->GetEntity(spawnerID);
	ASSERT_NE(spawnerObject, nullptr);
	EXPECT_FALSE(spawnerObject->GetIsGhostingCandidate());
	EXPECT_FALSE(spawnerObject->IsSleeping());

	const auto current = [spawnerID] {
		GameMessages::SpawnerGetCurrentSpawned msg;
		msg.Send(spawnerID);
		return msg.iSpawned;
	};
	const auto frame = [] { Game::entityManager->UpdateEntities(0.5f); };

	EXPECT_EQ(current(), 0);
	frame();
	ASSERT_EQ(current(), 1);

	const auto spawned = Game::zoneManager->GetSpawner(spawnerID)->GetSpawnedObjectIDs();
	ASSERT_EQ(spawned.size(), 1u);
	Game::entityManager->GetEntity(spawned[0])->Kill();
	EXPECT_EQ(current(), 0);
	for (int i = 0; i < 3; i++) {
		frame();
		EXPECT_EQ(current(), 0) << "frame " << i;
	}
	frame();
	EXPECT_EQ(current(), 1);

	Game::zoneManager->RemoveSpawner(spawnerID);
}
