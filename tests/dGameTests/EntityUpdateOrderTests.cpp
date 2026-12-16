#include "GameDependencies.h"

#include "Entity.h"
#include "EntityManager.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

// A frame runs every object once, in object ID order, whatever order they were made in
class EntityUpdateOrderTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }

	void TearDown() override {
		for (const auto& entity : entities) if (entity) Game::entityManager->_removeEntity(entity->GetObjectID());
		entities.clear();
		TearDownDependencies();
	}

	Entity* Add(const LWOOBJID id) {
		auto& entity = entities.emplace_back(std::make_unique<Entity>(id, info));
		Game::entityManager->_addEntity(entity.get());
		return entity.get();
	}

	// The object's timer (0 seconds) goes off in its second update: one update starts it, the next runs it
	void Record(Entity& entity, std::function<void()> also = {}) {
		const auto id = entity.GetObjectID();
		entity.AddCallbackTimer(0.0f, [this, id, also] {
			ran.push_back(id);
			if (also) also();
		});
	}

	static void Frame() { Game::entityManager->UpdateEntities(0.1f); }

	std::vector<std::unique_ptr<Entity>> entities;
	std::vector<LWOOBJID> ran;
};

TEST_F(EntityUpdateOrderTests, ObjectsRunInObjectIdOrder) {
	for (const LWOOBJID id : { 30, 10, 40, 20 }) Record(*Add(id));
	Frame();
	EXPECT_TRUE(ran.empty());
	Frame();
	EXPECT_EQ(ran, (std::vector<LWOOBJID>{ 10, 20, 30, 40 }));
}

// An object gone during the frame isn't run (no stale pointer)
TEST_F(EntityUpdateOrderTests, AnObjectRemovedDuringTheFrameIsNotRun) {
	Record(*Add(20));
	Record(*Add(10), [this] {
		Game::entityManager->_removeEntity(20);
		entities.front().reset();
	});
	Frame();
	Frame();
	EXPECT_EQ(ran, (std::vector<LWOOBJID>{ 10 }));
}

// An object made during the frame first runs in the next one, even with an ID after the one that made it
TEST_F(EntityUpdateOrderTests, AnObjectMadeDuringTheFrameRunsFromTheNext) {
	Record(*Add(10), [this] { Record(*Add(15)); });
	Frame();
	Frame(); // 10 runs and makes 15, which this frame skips
	EXPECT_EQ(ran, (std::vector<LWOOBJID>{ 10 }));
	Frame(); // 15's first update starts its timer
	EXPECT_EQ(ran, (std::vector<LWOOBJID>{ 10 }));
	Frame();
	EXPECT_EQ(ran, (std::vector<LWOOBJID>{ 10, 15 }));
}
