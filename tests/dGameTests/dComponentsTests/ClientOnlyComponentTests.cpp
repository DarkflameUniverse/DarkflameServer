// Components the client makes that the server keeps for loader parity only: nothing of them is sent or done on the
// server, but objects get them when (and only when) the client's loader makes them.
#include "GameDependencies.h"

#include "BuffComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDObjectsTable.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "StatusEffectComponent.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>

class ClientOnlyComponentTests : public GameDependenciesTest {
protected:
	static constexpr LOT TestLot = 90501;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
		CDObjects object{};
		object.id = TestLot;
		CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(TestLot, object);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(TestLot), 0);
	}

	void TearDown() override {
		TearDownDependencies();
	}

	static void Register(const eReplicaComponentType type, const int32_t id) {
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(type) << 32 | TestLot, id);
	}

	std::unique_ptr<Entity> Load() {
		EntityInfo testInfo = info;
		testInfo.lot = TestLot;
		auto entity = std::make_unique<Entity>(1, testInfo);
		entity->Initialize();
		return entity;
	}
};

// CreateDestroyableComponents: a destroyable registry entry makes a status effect component (id -1), the buff
// component and the destroyable
TEST_F(ClientOnlyComponentTests, ADestroyableEntryMakesAStatusEffectComponent) {
	auto plain = Load();
	EXPECT_FALSE(plain->GetComponent<StatusEffectComponent>());

	Register(eReplicaComponentType::DESTROYABLE, 4);
	auto destroyable = Load();
	ASSERT_TRUE(destroyable->GetComponent<DestroyableComponent>());
	EXPECT_TRUE(destroyable->GetComponent<BuffComponent>());
	auto* const statusEffects = destroyable->GetComponent<StatusEffectComponent>();
	ASSERT_TRUE(statusEffects);
	EXPECT_EQ(statusEffects->GetComponentID(), -1);
}
