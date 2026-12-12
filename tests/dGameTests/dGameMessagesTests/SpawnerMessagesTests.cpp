#include "SpawnerMessages.h"

#include <gtest/gtest.h>

// The spawner messages are server only (never on the wire): what is checked is that each carries its own message ID
// and the defaults a script gets when it leaves a field out.
TEST(SpawnerMessagesTests, EachMessageHasItsID) {
	EXPECT_EQ(GameMessages::SpawnerActivate().msgId, MessageType::Game::SPAWNER_ACTIVATE);
	EXPECT_EQ(GameMessages::SpawnerDeactivate().msgId, MessageType::Game::SPAWNER_DEACTIVATE);
	EXPECT_EQ(GameMessages::SpawnerReset().msgId, MessageType::Game::SPAWNER_RESET);
	EXPECT_EQ(GameMessages::SpawnerDestroyObjects().msgId, MessageType::Game::SPAWNER_DESTROY_OBJECTS);
	EXPECT_EQ(GameMessages::SpawnerIsActive().msgId, MessageType::Game::SPAWNER_IS_ACTIVE);
	EXPECT_EQ(GameMessages::SpawnerGetTotalSpawned().msgId, MessageType::Game::SPAWNER_GET_TOTAL_SPAWNED);
	EXPECT_EQ(GameMessages::SpawnerGetCurrentSpawned().msgId, MessageType::Game::SPAWNER_GET_CURRENT_SPAWNED);
	EXPECT_EQ(GameMessages::SpawnerGetNumToMaintain().msgId, MessageType::Game::SPAWNER_GET_NUM_TO_MAINTAIN);
	EXPECT_EQ(GameMessages::SpawnerGetNumNodes().msgId, MessageType::Game::SPAWNER_GET_NUM_NODES);
	EXPECT_EQ(GameMessages::SpawnerSetNumToMaintain().msgId, MessageType::Game::SPAWNER_SET_NUM_TO_MAINTAIN);
	EXPECT_EQ(GameMessages::SpawnerSetMaxToSpawn().msgId, MessageType::Game::SPAWNER_SET_MAX_TO_SPAWN);
	EXPECT_EQ(GameMessages::SpawnerGetMaxToSpawn().msgId, MessageType::Game::SPAWNER_GET_MAX_TO_SPAWN);
	EXPECT_EQ(GameMessages::SpawnerGetRespawnTime().msgId, MessageType::Game::SPAWNER_GET_RESPAWN_TIME);
	EXPECT_EQ(GameMessages::SpawnerSetRespawnTime().msgId, MessageType::Game::SPAWNER_SET_RESPAWN_TIME);
	EXPECT_EQ(GameMessages::SpawnerGetAllObjectIDsSpawned().msgId, MessageType::Game::SPAWNER_GET_ALL_OBJECT_IDS_SPAWNED);
	EXPECT_EQ(GameMessages::SpawnerSpawnNewAtIndex().msgId, MessageType::Game::SPAWNER_SPAWN_NEW_AT_INDEX);
	EXPECT_EQ(GameMessages::SpawnerSetSpawnTemplateID().msgId, MessageType::Game::SPAWNER_SET_SPAWN_TEMPLATE_ID);
	EXPECT_EQ(GameMessages::SpawnerGetSpawnTemplateID().msgId, MessageType::Game::SPAWNER_GET_SPAWN_TEMPLATE_ID);
	EXPECT_EQ(GameMessages::GetPositionOfSpawner().msgId, MessageType::Game::GET_POSITION_OF_SPAWNER);
	EXPECT_EQ(GameMessages::GetRotationOfSpawner().msgId, MessageType::Game::GET_ROTATION_OF_SPAWNER);
	EXPECT_EQ(GameMessages::NotifySpawnerOfDeath().msgId, MessageType::Game::NOTIFY_SPAWNER_OF_DEATH);
	EXPECT_EQ(GameMessages::SpawnedObjectLoaded().msgId, MessageType::Game::SPAWNED_OBJECT_LOADED);
	EXPECT_EQ(GameMessages::GetSpawnedObjectSpawnerInfo().msgId, MessageType::Game::GET_SPAWNED_OBJECT_SPAWNER_INFO);
}

TEST(SpawnerMessagesTests, Defaults) {
	EXPECT_TRUE(GameMessages::SpawnerDestroyObjects().bDieSilent);
	EXPECT_FALSE(GameMessages::SpawnerActivate().bUseRespawnTime);
	EXPECT_FALSE(GameMessages::SpawnerReset().bUseRespawnTime);
	EXPECT_EQ(GameMessages::SpawnerSetSpawnTemplateID().iObjTemplate, LOT_NULL);
	EXPECT_EQ(GameMessages::GetPositionOfSpawner().nodeID, -1);
	const GameMessages::GetRotationOfSpawner rotation;
	EXPECT_EQ(rotation.nodeID, -1);
	EXPECT_EQ(rotation.w, 1.0f);
	EXPECT_EQ(rotation.x, 0.0f);
	EXPECT_EQ(GameMessages::SpawnedObjectLoaded().spawnNode, -1);
	const GameMessages::GetSpawnedObjectSpawnerInfo info;
	EXPECT_EQ(info.spawnerID, LWOOBJID_EMPTY);
	EXPECT_EQ(info.spawnerNodeIndex, -1);
}
