#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "Entity.h"
#include "SwitchComponent.h"
#include "BouncerComponent.h"
#include "EffectsMessages.h"
#include "PetMessages.h"
#include "ScriptMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "PacketTestUtils.h"

#include "ScriptComponent.h"
#include "CppScripts.h"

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

// The switch's object hears ObjectActivated / ObjectDeactivated with who pressed it and who stepped off (the
// switch as objectActivatedID); a timer letting it go names the switch
TEST_F(SwitchComponentTests, SwitchTellsItsObject) {
	std::vector<std::pair<bool, LWOOBJID>> heard;
	std::vector<LWOOBJID> switches;
	const auto listen = [&heard, &switches](Entity& entity) {
		entity.RegisterMsg(MessageType::Game::OBJECT_ACTIVATED, [&heard, &switches](GameMessages::GameMsg& msg) {
			const auto& activated = static_cast<GameMessages::ObjectActivated&>(msg);
			heard.emplace_back(true, activated.activatorID);
			switches.push_back(activated.objectActivatedID);
			return true;
		});
		entity.RegisterMsg(MessageType::Game::OBJECT_DEACTIVATED, [&heard, &switches](GameMessages::GameMsg& msg) {
			const auto& deactivated = static_cast<GameMessages::ObjectDeactivated&>(msg);
			heard.emplace_back(false, deactivated.deactivatorID);
			switches.push_back(deactivated.objectActivatedID);
			return true;
		});
	};
	MakeSwitch(true, false, 1);
	listen(*switchEntity);
	switchComponent->EnterIfResponding(first);
	switchComponent->EntityLeave(first);
	ASSERT_EQ(heard.size(), 2u);
	EXPECT_EQ(heard[0], std::make_pair(true, first->GetObjectID()));
	EXPECT_EQ(heard[1], std::make_pair(false, first->GetObjectID()));
	EXPECT_EQ(switches, std::vector<LWOOBJID>(2, switchEntity->GetObjectID()));
	heard.clear();
	MakeSwitch(false, true, 1);
	listen(*switchEntity);
	switchComponent->EnterIfResponding(first);
	switchComponent->Run(10.0f);
	ASSERT_EQ(heard.size(), 2u);
	EXPECT_EQ(heard[1], std::make_pair(false, switchEntity->GetObjectID()));
	switchEntity.reset();
}

// A pet bouncer (Pet Cove, LOT 7619 switches and LOT 7625 bouncers): the switch responds to pets (faction 99) and is
// neither a pressure nor a timed switch.
class PetBouncerTests : public GameDependenciesTest {
protected:
	// Every pet's jump animation (Animations, animation_type "jump")
	static constexpr float JUMP_LENGTH = 1.2f;

	std::unique_ptr<Entity> switchEntity;
	std::unique_ptr<Entity> bouncerEntity;
	Entity* pet = nullptr;
	Entity* otherPet = nullptr;
	Entity* player = nullptr;
	Entity* otherPlayer = nullptr;
	SwitchComponent* switchComponent = nullptr;
	BouncerComponent* bouncer = nullptr;
	std::vector<bool> notified;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		pet = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895893344);
		pet->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(99);
		otherPet = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895892623);
		otherPet->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(99);
		player = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 1152921507051526996);
		player->AddComponent<DestroyableComponent>(-1)->AddFactionNoLookup(1);
		otherPlayer = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 1152921507051526997);

		bouncerEntity = std::make_unique<Entity>(288300744895889577, info);
		bouncer = bouncerEntity->AddComponent<BouncerComponent>(0);

		switchEntity = std::make_unique<Entity>(288300744895889578, info);
		switchEntity->SetVar<std::u16string>(u"respond_to_faction", u"99");
		switchEntity->SetVar<int32_t>(u"switch_reset_time", 5);
		switchEntity->SetVar<bool>(u"is_pressure_switch", false);
		switchEntity->SetVar<bool>(u"is_timed_switch", false);
		switchComponent = switchEntity->AddComponent<SwitchComponent>(0);
		switchComponent->LoadConfigData();
		switchComponent->SetPetBouncer(bouncer);
		switchComponent->AddActivationCallback([this](const bool active) { notified.push_back(active); });
	}

	void TearDown() override {
		switchEntity.reset();
		bouncerEntity.reset();
		TearDownDependencies();
	}

	// The game messages sent while running the switch for deltaTime
	std::vector<CapturedPacket> RunFor(const float deltaTime) {
		return PacketTestUtils::Capture([&] { switchComponent->Run(deltaTime); });
	}

	// The messages of one bounce: on, a request for each player on it, the bounce effect, off
	void ExpectBounce(const std::vector<CapturedPacket>& sent, const std::vector<LWOOBJID>& bounced) {
		std::vector<MessageType::Game> expected{ MessageType::Game::BOUNCER_ACTIVE_STATUS };
		for (size_t i = 0; i < bounced.size(); i++) expected.push_back(MessageType::Game::REQUEST_CLIENT_BOUNCE);
		expected.push_back(MessageType::Game::PLAY_FX_EFFECT);
		expected.push_back(MessageType::Game::BOUNCER_ACTIVE_STATUS);
		EXPECT_EQ(GameMessageTestUtils::SentGameMessageIds(sent), expected);

		const auto status = GameMessageTestUtils::SentGameMessages<GameMessages::BouncerActiveStatus>(sent);
		ASSERT_EQ(status.size(), 2u);
		EXPECT_EQ(status[0].target, bouncerEntity->GetObjectID());
		EXPECT_TRUE(status[0].bActive);
		EXPECT_FALSE(status[1].bActive);

		const auto requests = GameMessageTestUtils::SentGameMessages<GameMessages::RequestClientBounce>(sent);
		ASSERT_EQ(requests.size(), bounced.size());
		for (size_t i = 0; i < bounced.size(); i++) {
			EXPECT_EQ(requests[i].target, bouncerEntity->GetObjectID());
			EXPECT_EQ(requests[i].BounceTargetID, bounced[i]);
			EXPECT_EQ(requests[i].RequestSourceID, bouncerEntity->GetObjectID());
			EXPECT_EQ(requests[i].BounceTargetPosOnServer, NiPoint3Constant::ZERO);
			EXPECT_EQ(requests[i].BouncedObjLinVel, NiPoint3Constant::ZERO);
			EXPECT_TRUE(requests[i].bAllBounced);
			EXPECT_FALSE(requests[i].bAllowClientOverride);
		}

		const auto effects = GameMessageTestUtils::SentGameMessages<GameMessages::PlayFXEffect>(sent);
		ASSERT_EQ(effects.size(), 1u);
		EXPECT_EQ(effects[0].target, bouncerEntity->GetObjectID());
		EXPECT_EQ(effects[0].effectID, -1);
		EXPECT_EQ(effects[0].effectType, u"onbounce");
		EXPECT_EQ(effects[0].name, "BounceEffect");
	}
};

// The jump: the switch's effect and the switch is pressed, but the bouncer stays off; once the pet lands, in one tick,
// the bouncer turns on, bounces the player on it, plays its effect, turns off and the switch lets go
TEST_F(PetBouncerTests, BounceWhenThePetLands) {
	bouncer->PlayerEnter(player);
	const auto jump = PacketTestUtils::Capture([&] { switchComponent->PetJumped(pet, JUMP_LENGTH); });
	EXPECT_EQ(GameMessageTestUtils::SentGameMessageIds(jump), (std::vector{ MessageType::Game::PLAY_FX_EFFECT }));
	const auto trigger = GameMessageTestUtils::SentGameMessages<GameMessages::PlayFXEffect>(jump);
	ASSERT_EQ(trigger.size(), 1u);
	EXPECT_EQ(trigger[0].target, switchEntity->GetObjectID());
	EXPECT_EQ(trigger[0].effectID, 2602);
	EXPECT_EQ(trigger[0].effectType, u"pettriggeractive");
	EXPECT_TRUE(switchComponent->GetActive());
	EXPECT_FALSE(bouncer->GetPetBouncerEnabled());

	EXPECT_TRUE(RunFor(1.0f).empty());
	EXPECT_TRUE(switchComponent->GetActive());

	ExpectBounce(RunFor(0.25f), { player->GetObjectID() });
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_FALSE(bouncer->GetPetBouncerEnabled());
	EXPECT_EQ(notified, (std::vector<bool>{ true, false }));

	// The editor's 5 second reset time does nothing afterwards
	EXPECT_TRUE(RunFor(10.0f).empty());
}

// Only the players in the bouncer's volume are bounced; with none on it, it still turns on, plays its effect and off
TEST_F(PetBouncerTests, BouncesThePlayersInItsVolume) {
	bouncer->PlayerEnter(player);
	bouncer->PlayerEnter(otherPlayer);
	bouncer->PlayerEnter(player);
	switchComponent->PetJumped(pet, JUMP_LENGTH);
	ExpectBounce(RunFor(JUMP_LENGTH), { player->GetObjectID(), otherPlayer->GetObjectID() });

	bouncer->PlayerLeave(player);
	bouncer->PlayerLeave(otherPlayer);
	switchComponent->PetJumped(pet, JUMP_LENGTH);
	ExpectBounce(RunFor(JUMP_LENGTH), {});
}

// Two pets jumping on one switch within a second: a bounce for each, each when its pet lands
TEST_F(PetBouncerTests, DoubleJumpBouncesTwice) {
	bouncer->PlayerEnter(player);
	switchComponent->PetJumped(pet, JUMP_LENGTH);
	EXPECT_TRUE(RunFor(0.3f).empty());
	const auto second = PacketTestUtils::Capture([&] { switchComponent->PetJumped(otherPet, JUMP_LENGTH); });
	EXPECT_EQ(GameMessageTestUtils::SentGameMessageIds(second), (std::vector{ MessageType::Game::PLAY_FX_EFFECT }));

	ExpectBounce(RunFor(0.95f), { player->GetObjectID() });
	EXPECT_FALSE(switchComponent->GetActive());

	ExpectBounce(RunFor(0.3f), { player->GetObjectID() });
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_EQ(notified, (std::vector<bool>{ true, false }));
	EXPECT_TRUE(RunFor(10.0f).empty());
}

// Only a pet jumping on it presses a pet bouncer's switch: not a pet or player touching it, nor another faction's jump
TEST_F(PetBouncerTests, OnlyAPetsJumpPresses) {
	switchComponent->EnterIfResponding(pet);
	switchComponent->EnterIfResponding(player);
	EXPECT_FALSE(switchComponent->GetActive());

	const auto sent = PacketTestUtils::Capture([&] { switchComponent->PetJumped(player, JUMP_LENGTH); });
	EXPECT_TRUE(sent.empty());
	EXPECT_FALSE(switchComponent->GetActive());
	EXPECT_TRUE(RunFor(JUMP_LENGTH).empty());
}
