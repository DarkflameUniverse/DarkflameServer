#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "ZoneScenes.h"

class SceneGhostingTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// Objects keep the scene they were placed in, which scene ghosting goes by; objects from no scene go by their position
TEST_F(SceneGhostingTest, EntitiesKeepTheirScene) {
	EntityInfo placed = info;
	placed.scene = 12;
	const auto fromScene = std::make_unique<Entity>(20, placed);
	EXPECT_EQ(fromScene->GetScene(), 12);
	const auto spawned = std::make_unique<Entity>(21, info);
	EXPECT_EQ(spawned->GetScene(), -1);

	// A player standing in scene 3, whose client keeps 0, 3 and 5 loaded
	const std::set<uint32_t> loaded{ 0, 3, 5 };
	EXPECT_FALSE(ZoneScenes::InLoadedScene(fromScene->GetScene(), 3, loaded)); // placed in scene 12, though it stands in 3
	EXPECT_TRUE(ZoneScenes::InLoadedScene(spawned->GetScene(), 5, loaded));
	EXPECT_FALSE(ZoneScenes::InLoadedScene(spawned->GetScene(), 12, loaded));
}

// Ghosting is off in the property zones, the Ninjago ones (2050-2053) too, and on in the worlds around them
TEST_F(SceneGhostingTest, PropertyZonesHaveNoGhosting) {
	for (const LWOMAPID zone : { 1150, 1151, 1250, 1251, 1350, 1450, 2050, 2051, 2052, 2053 }) {
		EXPECT_TRUE(EntityManager::IsGhostingExcludedZone(zone)) << zone;
	}
	for (const LWOMAPID zone : { 1100, 1200, 2000, 2001, 2054 }) {
		EXPECT_FALSE(EntityManager::IsGhostingExcludedZone(zone)) << zone;
	}
}
