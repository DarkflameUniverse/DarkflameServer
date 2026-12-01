#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "Entity.h"
#include "SwitchComponent.h"

#include <gtest/gtest.h>

// A floor switch's level config: a pressure switch that does not deactivate with a timer stays pressed while enough
// users of a faction it responds to stand on it, and a timed switch resets after its timer.
class SwitchComponentTests : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> switchEntity;
	Entity* first = nullptr;
	Entity* second = nullptr;
	SwitchComponent* switchComponent = nullptr;
	std::vector<bool> notified;

	void SetUp() override {
		SetUpDependencies();
		// Creating an entity looks its LOT up in the CDClient; the users are in the entity manager, as a user that is
		// gone from the world lets go of a pressure switch
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		first = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900310);
		first->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(1);
		second = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900311);
		second->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(1);
	}

	void MakeSwitch(const bool pressure, const bool timed, const uint32_t usersRequired) {
		switchEntity = std::make_unique<Entity>(1, info);
		switchEntity->SetVar<std::u16string>(u"respond_to_faction", u"1");
		switchEntity->SetVar<int32_t>(u"switch_reset_time", 5);
		switchEntity->SetVar<bool>(u"is_pressure_switch", pressure);
		switchEntity->SetVar<bool>(u"is_timed_switch", timed);
		switchEntity->SetVar<uint32_t>(u"switch_users_required", usersRequired);
		switchComponent = switchEntity->AddComponent<SwitchComponent>(0);
		switchComponent->LoadConfigData();
		switchComponent->AddActivationCallback([this](const bool active) { notified.push_back(active); });
	}

	void TearDown() override {
		switchEntity.reset();
		TearDownDependencies();
	}
};

// The Ninjago Monastery attic switches: is_pressure_switch, not timed, one user required
TEST_F(SwitchComponentTests, PressureSwitchStaysDownWhileOccupied) {
	MakeSwitch(true, false, 1);
	switchComponent->EnterIfResponding(first);
	EXPECT_TRUE(switchComponent->GetActive());

	// Its reset time does not apply
	switchComponent->Run(10.0f);
	EXPECT_TRUE(switchComponent->GetActive());

	switchComponent->EnterIfResponding(second);
	switchComponent->EntityLeave(first);
	EXPECT_TRUE(switchComponent->GetActive());

	switchComponent->EntityLeave(second);
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_EQ(notified, (std::vector<bool>{ true, false }));
}

TEST_F(SwitchComponentTests, PressureSwitchWaitsForTheUsersRequired) {
	MakeSwitch(true, false, 2);
	switchComponent->EnterIfResponding(first);
	EXPECT_FALSE(switchComponent->GetActive());
	switchComponent->EnterIfResponding(second);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->EntityLeave(second);
	EXPECT_FALSE(switchComponent->GetActive());
}

TEST_F(SwitchComponentTests, TimedSwitchResetsAfterItsTimer) {
	MakeSwitch(false, true, 1);
	switchComponent->EnterIfResponding(first);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->EntityLeave(first);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->Run(4.0f);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->Run(1.5f);
	EXPECT_FALSE(switchComponent->GetActive());
}

TEST_F(SwitchComponentTests, OtherFactionsDoNotPress) {
	MakeSwitch(true, false, 1);
	Entity enemy(4, info);
	enemy.AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(4);
	switchComponent->EnterIfResponding(&enemy);
	EXPECT_FALSE(switchComponent->GetActive());
}

// Neither is_pressure_switch nor is_timed_switch: switch_reset_time (5 on every placed switch) does not apply, and the
// switch stays down after its user steps off
TEST_F(SwitchComponentTests, UntimedSwitchStaysDown) {
	MakeSwitch(false, false, 1);
	switchComponent->EnterIfResponding(first);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->EntityLeave(first);
	switchComponent->Run(5.5f);
	switchComponent->Run(60.0f);
	EXPECT_TRUE(switchComponent->GetActive());
	EXPECT_EQ(notified, (std::vector<bool>{ true }));
}

// The Pet Cove partner switch (LOT 7643): timed, reset after 1 second
TEST_F(SwitchComponentTests, TimedSwitchUsesItsResetTime) {
	MakeSwitch(false, true, 1);
	switchEntity->SetVar<int32_t>(u"switch_reset_time", 1);
	switchComponent->LoadConfigData();
	switchComponent->EnterIfResponding(first);
	switchComponent->Run(0.9f);
	EXPECT_TRUE(switchComponent->GetActive());
	switchComponent->Run(0.2f);
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_EQ(notified, (std::vector<bool>{ true, false }));
}

// The Ninjago cave prison buttons (LOT 16144): not pickable and without a phantom volume, nothing presses them and
// L_CAVE_PRISON_CAGE animates them; their switch is never pressed by time passing
TEST_F(SwitchComponentTests, CavePrisonButtonIsLeftAlone) {
	MakeSwitch(false, false, 1);
	switchComponent->Run(5.5f);
	switchComponent->Run(60.0f);
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_TRUE(notified.empty());
}
