// The race activators (L_GF_RACE_INSTANCER): a dragged car is approved for the match, and a double-clicked car near the
// activator starts the client's lobby (bPassedCheck) with the lobby line as its within shape tooltip
#include "GameDependencies.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "ObjectMessages.h"
#include "Preconditions.h"
#include "ProximityMonitorComponent.h"
#include "ScriptComponent.h"
#include "dpEntity.h"
#include "eReplicaComponentType.h"
#include "ai/GF/GfRaceInstancer.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>

using namespace GameMessageTestUtils;

class GfRaceInstancerTests : public GameDependenciesTest {
protected:
	static constexpr LOT ACTIVATOR = 10413;
	static constexpr LOT BRICK = 6194;
	static constexpr int32_t ACTIVITY = 42;
	static inline uint32_t nextPrecondition = 93000;

	GfRaceInstancer script;
	Entity* activator{};
	Entity* player{};
	Item* car{};
	Item* brick{};
	std::unique_ptr<dpEntity> playerBody;
	LWOOBJID nextID = 0x1000000000009500LL;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const auto lot : { GfRaceInstancer::RACE_CAR, BRICK }) {
			const auto componentID = static_cast<uint32_t>(97000 + lot);
			registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
			registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
			CDItemComponent component{};
			component.id = componentID;
			component.stackSize = 1;
			CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
		}
		registry.insert_or_assign(static_cast<uint64_t>(ACTIVATOR), 0);
		registry.insert_or_assign(1ULL, 0);

		auto activatorInfo = info;
		activatorInfo.lot = ACTIVATOR;
		activatorInfo.settings.Insert<float>(u"interaction_distance", 16.0f);
		activator = Game::entityManager->CreateEntity(activatorInfo, nullptr, nullptr, false, nextID++);
		activator->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
		// The activator's activity (its activity component's)
		activator->RegisterMsg(MessageType::Game::GET_ACTIVITY_ID, [](GameMessages::GameMsg& msg) {
			static_cast<GameMessages::GetActivityID&>(msg).activityID = ACTIVITY;
			return true;
		});
		script.OnStartup(activator);

		auto playerInfo = info;
		playerInfo.lot = 1;
		player = Game::entityManager->CreateEntity(playerInfo, nullptr, nullptr, false, nextID++);
		auto* const inventory = player->AddComponent<InventoryComponent>(-1);
		auto* const items = inventory->GetInventory(eInventoryType::ITEMS);
		car = new Item(nextID++, GfRaceInstancer::RACE_CAR, items, 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
		brick = new Item(nextID++, BRICK, items, 1, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
		playerBody = std::make_unique<dpEntity>(player->GetObjectID(), 0.01f, false);
	}

	void TearDown() override {
		playerBody.reset();
		TearDownDependencies();
	}

	// Puts the player at the position and lets the activator's proximity see it
	void MovePlayer(const NiPoint3& position) {
		playerBody->SetPosition(position);
		const auto& proximities = activator->GetComponent<ProximityMonitorComponent>()->GetProximitiesData();
		ASSERT_TRUE(proximities.contains("Interaction_Distance"));
		proximities.at("Interaction_Distance")->CheckCollision(playerBody.get());
	}

	GameMessages::CheckWithinBounds Ask(const LWOOBJID item) {
		GameMessages::CheckWithinBounds bounds;
		bounds.target = activator->GetObjectID();
		bounds.point = player->GetPosition();
		bounds.requestingObj = item;
		bounds.halfExtents = NiPoint3(1.0f, 1.0f, 1.0f);
		EXPECT_TRUE(activator->HandleMsg(bounds));
		return bounds;
	}
};

// In range: bPassedCheck names the player and the car, and the tooltip is the lobby line. The activator never says in
// bounds, so the precondition itself fails with that line.
TEST_F(GfRaceInstancerTests, ACarDoubleClickedInRangeStartsTheLobby) {
	MovePlayer(NiPoint3(5.0f, 0.0f, 0.0f));
	const auto bounds = Ask(car->GetId());
	EXPECT_FALSE(bounds.bInBounds);
	EXPECT_TRUE(bounds.wasAbleToCheckBounds);
	EXPECT_EQ(bounds.altMessage, u"MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE");
	EXPECT_EQ(activator->GetNetworkVar<LWOOBJID>(u"bPassedCheck.1"), player->GetObjectID());
	EXPECT_EQ(activator->GetNetworkVar<LWOOBJID>(u"bPassedCheck.2"), car->GetId());

	// The race car's precondition (110: within shape of 6475 or 10413) reaches it with the car as the requester
	const auto row = nextPrecondition++;
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (" + std::to_string(row) + ", 10, '6475,10413', 0, 255);");
	std::u16string reason;
	EXPECT_FALSE(Preconditions::Check(player, row, PreconditionContext::None, car->GetId(), &reason));
	EXPECT_EQ(reason, u"MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE");
}

// Out of range, or an item the player in range doesn't hold: nothing is set and there is no tooltip
TEST_F(GfRaceInstancerTests, OutOfRangeIsNotPassed) {
	MovePlayer(NiPoint3(40.0f, 0.0f, 0.0f));
	auto bounds = Ask(car->GetId());
	EXPECT_TRUE(bounds.altMessage.empty());
	EXPECT_EQ(activator->GetNetworkVar<LWOOBJID>(u"bPassedCheck.1"), LWOOBJID_EMPTY);

	MovePlayer(NiPoint3(5.0f, 0.0f, 0.0f));
	bounds = Ask(nextID + 100);
	EXPECT_TRUE(bounds.altMessage.empty());
	EXPECT_EQ(activator->GetNetworkVar<LWOOBJID>(u"bPassedCheck.1"), LWOOBJID_EMPTY);
}

// The proximity is one short of the interaction distance
TEST_F(GfRaceInstancerTests, TheRangeIsOneShortOfTheInteractionDistance) {
	MovePlayer(NiPoint3(15.5f, 0.0f, 0.0f));
	EXPECT_TRUE(Ask(car->GetId()).altMessage.empty());
	MovePlayer(NiPoint3(13.5f, 0.0f, 0.0f));
	EXPECT_EQ(Ask(car->GetId()).altMessage, u"MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE");
}

// A failed activator precondition still passes the check but hides the tooltip
TEST_F(GfRaceInstancerTests, AFailedActivatorPreconditionHidesTheTooltip) {
	const auto row = nextPrecondition++;
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (" + std::to_string(row) + ", 3, '6194', 1, 255);"); // the player holds one
	activator->SetVar<std::u16string>(u"CheckPrecondition", GeneralUtils::to_u16string(row));
	MovePlayer(NiPoint3(5.0f, 0.0f, 0.0f));
	EXPECT_EQ(Ask(car->GetId()).altMessage, u"__DONT_DISPLAY_DIALOG__");
	EXPECT_EQ(activator->GetNetworkVar<LWOOBJID>(u"bPassedCheck.2"), car->GetId());
}

// A dragged car: approved for this activity when the player holds it; its ID goes to the destination map
TEST_F(GfRaceInstancerTests, ADraggedCarIsApproved) {
	const auto ask = [&](const int32_t activity, const std::optional<LWOOBJID> dropped) {
		GameMessages::MatchGetDataForPlayer data;
		data.target = activator->GetObjectID();
		data.player = player->GetObjectID();
		data.activityID = activity;
		if (dropped) data.playerChoices.Insert<std::u16string>(u"droppedItem", GeneralUtils::to_u16string(*dropped));
		EXPECT_TRUE(activator->HandleMsg(data));
		return data;
	};
	const auto approved = ask(ACTIVITY, car->GetId());
	EXPECT_TRUE(approved.bOK);
	EXPECT_EQ(approved.points, 1);
	ASSERT_TRUE(approved.finalValues.values.contains(u"droppedItem"));
	EXPECT_EQ(approved.finalValues.values.at(u"droppedItem")->GetValueType(), LDF_TYPE_OBJID);
	EXPECT_EQ(approved.finalValues.values.at(u"droppedItem")->GetValueAsString(), std::to_string(car->GetId()));

	EXPECT_FALSE(ask(ACTIVITY + 1, car->GetId()).bOK); // another activity
	EXPECT_FALSE(ask(ACTIVITY, std::nullopt).bOK); // nothing dropped
	EXPECT_FALSE(ask(ACTIVITY, brick->GetId()).bOK); // not a race car
	EXPECT_FALSE(ask(ACTIVITY, nextID + 100).bOK); // not held
}
