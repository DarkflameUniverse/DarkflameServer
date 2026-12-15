#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDObjectsTable.h"
#include "CDVehicleTables.h"
#include "Entity.h"
#include "HavokVehiclePhysicsComponent.h"
#include "ModuleAssemblyComponent.h"
#include "RacingMessages.h"
#include "RacingStatsComponent.h"

#include <memory>

// Racing stats (74) sum the racing module rows (63) of a car's parts; the car's vehicle values stay the plain
// VehiclePhysics row
class RacingStatsComponentTests : public GameDependenciesTest {
protected:
	static constexpr LOT CAR_LOT = 8092;
	static constexpr LOT ENGINE = 6585; // module 5: imagination 5
	static constexpr LOT WHEELS = 6592; // module 11: top speed 2, imagination 3
	static constexpr LOT CHASSIS = 7000; // no racing module

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { ENGINE, WHEELS, CHASSIS, CAR_LOT }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		Register(ENGINE, eReplicaComponentType::RACING_MODULE, 5);
		Register(WHEELS, eReplicaComponentType::RACING_MODULE, 11);
		auto& modules = CDClientManager::GetEntriesMutable<CDRacingModuleComponentTable>();
		modules[5] = CDRacingModuleComponent{ 0.0f, 0.0f, 0.0f, 0.0f, 5.0f };
		modules[11] = CDRacingModuleComponent{ 2.0f, 1.0f, 0.5f, 0.25f, 3.0f };
		CDClientManager::GetEntriesMutable<CDVehiclePhysicsTable>()[13] = CDVehiclePhysics{ { "fImaginationTankSize", 60.0f }, { "fMaxSpeed", 125.0f }, { "fBoostCostPerSecond", 15.0f } };
		auto& statMap = CDClientManager::GetEntriesMutable<CDVehicleStatMapTable>();
		statMap.push_back({ 1, "TopSpeed", "fMaxSpeed", 6.0f });
		statMap.push_back({ 5, "Imagination", "fBoostCostPerSecond", -1.0f });
		statMap.push_back({ 5, "Imagination", "fImaginationTankSize", 10.0f });
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDRacingModuleComponentTable>().clear();
		CDClientManager::GetEntriesMutable<CDVehiclePhysicsTable>().clear();
		CDClientManager::GetEntriesMutable<CDVehicleStatMapTable>().clear();
		CDClientManager::GetEntriesMutable<CDObjectsTable>().erase(CAR_LOT);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { ENGINE, WHEELS, CHASSIS, CAR_LOT }) {
			std::erase_if(registry, [lot](const auto& entry) { return static_cast<LOT>(entry.first & 0xFFFFFFFF) == lot; });
		}
		TearDownDependencies();
	}

	static void Register(const LOT lot, const eReplicaComponentType type, const int32_t id) {
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(type) << 32 | static_cast<uint64_t>(lot), id);
	}

	// A race car: module assembly, racing stats and vehicle physics 13, with the given parts
	std::unique_ptr<Entity> MakeCar(const std::u16string& parts) {
		info.lot = CAR_LOT;
		auto car = std::make_unique<Entity>(0x1000000000000040LL, info);
		car->AddComponent<ModuleAssemblyComponent>(5)->SetAssemblyPartsLOTs(parts);
		car->AddComponent<HavokVehiclePhysicsComponent>(13);
		car->AddComponent<RacingStatsComponent>(0)->Startup();
		Game::entityManager->_addEntity(car.get());
		return car;
	}
};

TEST_F(RacingStatsComponentTests, PartsWithARacingModuleAddTheirRows) {
	const auto total = RacingStatsComponent::SumParts(u"6585+6592+7000");
	EXPECT_FLOAT_EQ(total.topSpeed, 2.0f);
	EXPECT_FLOAT_EQ(total.acceleration, 1.0f);
	EXPECT_FLOAT_EQ(total.handling, 0.5f);
	EXPECT_FLOAT_EQ(total.stability, 0.25f);
	EXPECT_FLOAT_EQ(total.imagination, 8.0f);
	// The assembly's own form ("lot;lot;...;") and a part twice
	EXPECT_FLOAT_EQ(RacingStatsComponent::SumParts(u"6585;6585;").imagination, 10.0f);
	EXPECT_EQ(RacingStatsComponent::SumParts(u""), GameMessages::RacingStatModifiers{});
	EXPECT_EQ(RacingStatsComponent::SumParts(u"7000;notalot;"), GameMessages::RacingStatModifiers{});
}

TEST_F(RacingStatsComponentTests, TheCarAnswersGetRacingStatModifiers) {
	auto car = MakeCar(u"6585+6592");
	GameMessages::GetRacingStatModifiers get;
	ASSERT_TRUE(get.Send(car->GetObjectID()));
	EXPECT_FLOAT_EQ(get.modifiers.imagination, 8.0f);
	EXPECT_FLOAT_EQ(get.modifiers.topSpeed, 2.0f);

	GameMessages::SetRacingStatModifiers set;
	set.modifiers = { 1.0f, 2.0f, 3.0f, 4.0f, 0.0f };
	ASSERT_TRUE(set.Send(car->GetObjectID()));
	GameMessages::GetRacingStatModifiers after;
	after.Send(car->GetObjectID());
	EXPECT_EQ(after.modifiers, set.modifiers);
}

// The car's vehicle values are the plain VehiclePhysics row: the parts' totals never reach them (a +8 imagination
// car keeps the stock 60 tank)
TEST_F(RacingStatsComponentTests, VehicleStatsAreThePlainRow) {
	auto car = MakeCar(u"6585+6592");
	const auto* const physics = car->GetComponent<HavokVehiclePhysicsComponent>();
	EXPECT_FLOAT_EQ(car->GetComponent<RacingStatsComponent>()->GetModifiers().imagination, 8.0f);
	EXPECT_FLOAT_EQ(physics->GetVehicleStat("fImaginationTankSize"), 60.0f);
	EXPECT_FLOAT_EQ(physics->GetVehicleStat("fBoostCostPerSecond"), 15.0f);
	EXPECT_FLOAT_EQ(physics->GetVehicleStat("fMaxSpeed"), 125.0f);
	EXPECT_FLOAT_EQ(physics->GetVehicleStat("fNotAColumn"), 0.0f);

	GameMessages::SetRacingStatModifiers set;
	set.modifiers = { 5.0f, 5.0f, 5.0f, 5.0f, 5.0f };
	set.Send(car->GetObjectID());
	EXPECT_FLOAT_EQ(physics->GetVehicleStat("fImaginationTankSize"), 60.0f);
}

// The racing stats registry entry (id 0 on the race car) makes the component in the object load walk
TEST_F(RacingStatsComponentTests, TheRegistryEntryMakesTheComponent) {
	CDObjects object{};
	object.id = CAR_LOT;
	CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(CAR_LOT, object);
	info.lot = CAR_LOT;
	auto plain = std::make_unique<Entity>(1, info);
	plain->Initialize();
	EXPECT_FALSE(plain->GetComponent<RacingStatsComponent>());

	Register(CAR_LOT, eReplicaComponentType::RACING_STATS, 0);
	auto car = std::make_unique<Entity>(2, info);
	car->Initialize();
	EXPECT_TRUE(car->GetComponent<RacingStatsComponent>());
}
