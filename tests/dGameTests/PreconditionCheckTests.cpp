// Preconditions checked against a player, as LWOPreconditionComponent::CheckPrecondition checks them
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDPackageComponentTable.h"
#include "BaseVendorComponent.h"
#include "Character.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "LevelProgressionComponent.h"
#include "MissionComponent.h"
#include "MiniGameControlComponent.h"
#include "EntityManager.h"
#include "Preconditions.h"
#include "PetComponent.h"
#include "PetControlComponent.h"
#include "PlayerPetTamingComponent.h"
#include "PropertyEditorComponent.h"
#include "BuildModeTestUtils.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>
#include <cmath>
#include <memory>
#include <string>

using namespace GameMessageTestUtils;

class PreconditionCheckTests : public GameDependenciesTest {
protected:
	static constexpr LOT BRICK = 6194;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	InventoryComponent* inventory{};
	LWOOBJID nextId = 0x1000000000008000LL;
	// Preconditions are cached by id for the life of the process: every test takes ids of its own
	static inline uint32_t nextPrecondition = 91000;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");

		const auto componentID = static_cast<uint32_t>(96000 + BRICK);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(BRICK), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(BRICK), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 100;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);

		info.lot = 1;
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(0x1000000000000002LL, info);
		inventory = player->AddComponent<InventoryComponent>(-1); // before the character, so it doesn't load a save
		player->AddComponent<MissionComponent>(-1);
		player->AddComponent<DestroyableComponent>(-1);
		player->AddComponent<LevelProgressionComponent>(-1);
		player->AddComponent<PropertyEditorComponent>(-1);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
	}

	void TearDown() override {
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	uint32_t Row(const PreconditionType type, const std::string& values, const uint32_t count, const uint64_t validContexts) {
		const auto id = nextPrecondition++;
		CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (" + std::to_string(id) + ", " + std::to_string(static_cast<int32_t>(type)) +
			", '" + values + "', " + std::to_string(count) + ", " + std::to_string(validContexts) + ");");
		return id;
	}

	// The object's position, as its physics component would answer it
	static void PlaceAt(Entity& object, const NiPoint3& position) {
		object.RegisterMsg(MessageType::Game::GET_POSITION, [position](GameMessages::GameMsg& msg) {
			static_cast<GameMessages::GetPosition&>(msg).pos = position;
			return true;
		});
	}

	Item* Give(const eInventoryType type, const uint32_t count) {
		auto* const bag = inventory->GetInventory(type);
		return new Item(nextId++, BRICK, bag, static_cast<uint32_t>(bag->GetItems().size()), count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}
};

// A row is only looked at in the contexts it names; elsewhere the precondition passes. With no context at all it fails.
TEST_F(PreconditionCheckTests, ARowOutsideItsContextsPasses) {
	// The player holds none of the item, so each of these fails wherever it is looked at
	const auto everywhere = Row(PreconditionType::HasItem, "6194", 1, 255);
	const auto vendorsOnly = Row(PreconditionType::HasItem, "6194", 1, 3);
	const auto notWhenBound = Row(PreconditionType::HasItem, "6194", 1, 249);
	const auto nowhere = Row(PreconditionType::HasItem, "6194", 1, 0);

	EXPECT_FALSE(Preconditions::Check(player.get(), everywhere));
	EXPECT_FALSE(Preconditions::Check(player.get(), everywhere, PreconditionContext::BoundItem));

	EXPECT_TRUE(Preconditions::Check(player.get(), vendorsOnly));
	EXPECT_TRUE(Preconditions::Check(player.get(), vendorsOnly, PreconditionContext::BoundItem));
	EXPECT_FALSE(Preconditions::Check(player.get(), vendorsOnly, PreconditionContext::VendorBuy));

	EXPECT_FALSE(Preconditions::Check(player.get(), notWhenBound));
	EXPECT_TRUE(Preconditions::Check(player.get(), notWhenBound, PreconditionContext::BoundItem));

	EXPECT_FALSE(Preconditions::Check(player.get(), nowhere));
	EXPECT_FALSE(Preconditions::Check(player.get(), nowhere, PreconditionContext::VendorBuy));

	// A list takes the context to each of its rows
	const auto list = std::to_string(notWhenBound) + ";" + std::to_string(vendorsOnly);
	EXPECT_FALSE(PreconditionExpression(list).Check(player.get()));
	EXPECT_TRUE(PreconditionExpression(list).Check(player.get(), PreconditionContext::BoundItem));
}

// The in build check reads the player's build mode
TEST_F(PreconditionCheckTests, InBuildReadsTheBuildMode) {
	const auto inBuild = Row(PreconditionType::InBuild, "1", 1, 255);
	EXPECT_FALSE(Preconditions::Check(player.get(), inBuild));
	BuildModeTestUtils::SetBuildMode(*player, true);
	EXPECT_TRUE(Preconditions::Check(player.get(), inBuild));
	BuildModeTestUtils::SetBuildMode(*player, false);
	EXPECT_FALSE(Preconditions::Check(player.get(), inBuild));
}

// Type 19 passes while the player interacts with nothing
TEST_F(PreconditionCheckTests, NoInteractionPassesWhenNothingIsGoingOn) {
	EXPECT_TRUE(Preconditions::Check(player.get(), Row(PreconditionType::NoInteraction, "1", 1, 253)));
}

// Types 18 and 19 and the pet deployed check read the player's own pet components: the pet that is out and the pet being
// tamed
TEST_F(PreconditionCheckTests, PetChecksReadThePlayersPetComponents) {
	CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	auto* const petControl = player->AddComponent<PetControlComponent>(-1);
	auto* const petTaming = player->AddComponent<PlayerPetTamingComponent>(-1);
	constexpr LWOOBJID PET = 0x0000400000000100LL;
	info.lot = 3261;
	Entity pet(PET, info);
	pet.AddComponent<PetComponent>(1);
	Game::entityManager->_addEntity(&pet);

	const auto deployed = Row(PreconditionType::PetDeployed, "1", 1, 253);
	const auto taming = Row(PreconditionType::IsPetTaming, "1", 1, 253);
	const auto noInteraction = Row(PreconditionType::NoInteraction, "1", 1, 253);
	EXPECT_FALSE(Preconditions::Check(player.get(), deployed));
	EXPECT_FALSE(Preconditions::Check(player.get(), taming));
	EXPECT_TRUE(Preconditions::Check(player.get(), noInteraction));

	petControl->SetActivePet(PET);
	EXPECT_TRUE(Preconditions::Check(player.get(), deployed));
	petControl->ClearActivePet(PET);
	EXPECT_FALSE(Preconditions::Check(player.get(), deployed));

	petTaming->SetTamingPet(PET);
	EXPECT_TRUE(Preconditions::Check(player.get(), taming));
	EXPECT_FALSE(Preconditions::Check(player.get(), noInteraction));
	petTaming->ClearTamingPet(PET);
	EXPECT_FALSE(Preconditions::Check(player.get(), taming));
	EXPECT_TRUE(Preconditions::Check(player.get(), noInteraction));

	Game::entityManager->_removeEntity(PET);
}

// Types 16 and 17: a player who has not done the licence mission has licence level 0
TEST_F(PreconditionCheckTests, RacingLicenceOfAPlayerWithoutTheMission) {
	EXPECT_FALSE(Preconditions::Check(player.get(), Row(PreconditionType::HasRacingLicence, "1", 1, 253)));
	EXPECT_TRUE(Preconditions::Check(player.get(), Row(PreconditionType::DoesNotHaveRacingLicence, "1", 1, 253)));
}

// Types 2 and 3 count the item everywhere but in the vendor buy back inventory (the client's count sets ignoreBuyBack)
TEST_F(PreconditionCheckTests, ItemsSoldToAVendorAreNotHeld) {
	const auto hasFive = Row(PreconditionType::HasItem, "6194", 5, 255);
	const auto hasNone = Row(PreconditionType::DoesNotHaveItem, "6194", 1, 255);

	Give(eInventoryType::VENDOR_BUYBACK, 5);
	EXPECT_EQ(inventory->GetLotCount(BRICK), 5u);
	EXPECT_EQ(inventory->GetLotCountWithoutBuyBack(BRICK), 0u);
	EXPECT_FALSE(Preconditions::Check(player.get(), hasFive));
	EXPECT_TRUE(Preconditions::Check(player.get(), hasNone));
	// Nothing is taken as a cost from what the player no longer holds
	EXPECT_FALSE(Preconditions::Get(hasFive).GetItemCost(player.get()).has_value());

	Give(eInventoryType::ITEMS, 3);
	Give(eInventoryType::VAULT_ITEMS, 2);
	EXPECT_EQ(inventory->GetLotCountWithoutBuyBack(BRICK), 5u);
	EXPECT_TRUE(Preconditions::Check(player.get(), hasFive));
	EXPECT_FALSE(Preconditions::Check(player.get(), hasNone));
	EXPECT_EQ(Preconditions::Get(hasFive).GetItemCost(player.get()), (ItemCost{ BRICK, 5 }));
}

// Buying from a vendor checks the item's requirements in the vendor buy context: rows without that bit (the thinking
// hat one, 252) do not stop a purchase; the level ones (249) and the everywhere ones do
TEST_F(PreconditionCheckTests, VendorBuyChecksTheItemsRequirementsInItsContext) {
	const auto notAtVendors = Row(PreconditionType::HasItem, "6194", 1, 252);
	const auto level = Row(PreconditionType::HasItem, "6194", 1, 249);
	const auto everywhere = Row(PreconditionType::HasItem, "6194", 1, 255);

	EXPECT_TRUE(BaseVendorComponent::MeetsBuyRequirements(*player, ""));
	EXPECT_TRUE(BaseVendorComponent::MeetsBuyRequirements(*player, std::to_string(notAtVendors)));
	EXPECT_FALSE(BaseVendorComponent::MeetsBuyRequirements(*player, std::to_string(level)));
	EXPECT_FALSE(BaseVendorComponent::MeetsBuyRequirements(*player, std::to_string(notAtVendors) + ";" + std::to_string(everywhere)));

	Give(eInventoryType::ITEMS, 1);
	EXPECT_TRUE(BaseVendorComponent::MeetsBuyRequirements(*player, std::to_string(level)));
	EXPECT_TRUE(BaseVendorComponent::MeetsBuyRequirements(*player, std::to_string(notAtVendors) + ";" + std::to_string(everywhere)));
}

// A type the client does not know fails
TEST_F(PreconditionCheckTests, AnUnknownTypeFails) {
	EXPECT_FALSE(Preconditions::Check(player.get(), Row(static_cast<PreconditionType>(99), "1", 1, 255)));
}

// Type 12 (the FV Siege rows 27 to 29): the player's team in the zone control object's minigame has to be one of the
// values; no minigame, or no team, fails (LWOPreconditionComponent::CheckMinigameTeam)
TEST_F(PreconditionCheckTests, MinigameTeamIsTheZoneControlObjectsTeam) {
	const auto teamOne = Row(PreconditionType::TeamCheck, "1", 0, 253);
	const auto teamTwo = Row(PreconditionType::TeamCheck, "2", 0, 253);
	const auto either = Row(PreconditionType::TeamCheck, "1,2", 0, 253);
	EXPECT_FALSE(Preconditions::Check(player.get(), teamOne));

	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	EntityInfo zoneInfo = info;
	zoneInfo.lot = 999;
	auto* const zone = Game::entityManager->CreateEntity(zoneInfo, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	ASSERT_EQ(Game::entityManager->GetZoneControlEntity(), zone);
	EXPECT_FALSE(Preconditions::Check(player.get(), teamOne));
	auto* const minigame = zone->AddComponent<MiniGameControlComponent>(0);
	minigame->SetParameters(2, 4);
	EXPECT_FALSE(Preconditions::Check(player.get(), teamOne));
	EXPECT_FALSE(Preconditions::Check(player.get(), either));

	minigame->SetPlayerTeam(player->GetObjectID(), 1);
	EXPECT_TRUE(Preconditions::Check(player.get(), teamOne));
	EXPECT_FALSE(Preconditions::Check(player.get(), teamTwo));
	EXPECT_TRUE(Preconditions::Check(player.get(), either));

	minigame->SetPlayerTeam(player->GetObjectID(), 2);
	EXPECT_FALSE(Preconditions::Check(player.get(), teamOne));
	EXPECT_TRUE(Preconditions::Check(player.get(), teamTwo));

	minigame->RemovePlayer(player->GetObjectID());
	EXPECT_FALSE(Preconditions::Check(player.get(), teamTwo));
	EXPECT_FALSE(Precondition::MinigameTeamPasses(0, 0));
}

// Type 10 (within shape, rows 20, 43 and 110): every object of every target LOT is asked CheckWithinBounds with the
// player's position, the requesting item and half extents of 1. The first in bounds passes; otherwise the nearest one
// that could check gives the reason, which the failed precondition carries (the do not display value included). An
// object that doesn't answer could check (the default) and gives an empty reason: the client then shows the row's text.
TEST_F(PreconditionCheckTests, WithinShapeAsksEveryObjectOfTheTargets) {
	constexpr LWOOBJID CAR = 0x1000000000009000LL;
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	const auto withinShape = Row(PreconditionType::WithinShape, "6475,10413", 0, 255);

	// Nothing to ask: fails, with no reason
	std::u16string reason = u"unchanged";
	EXPECT_FALSE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, CAR, &reason));
	EXPECT_EQ(reason, u"unchanged");

	struct Answer { bool inBounds; bool able; std::u16string message; };
	std::vector<GameMessages::CheckWithinBounds> asked;
	const auto make = [&](const LOT lot, const LWOOBJID id, const NiPoint3& position, Answer* answer) {
		EntityInfo objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = position;
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(lot), 0);
		auto* const object = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, id);
		PlaceAt(*object, position);
		if (answer) object->RegisterMsg(MessageType::Game::CHECK_WITHIN_BOUNDS, [&asked, answer](GameMessages::GameMsg& msg) {
			auto& bounds = static_cast<GameMessages::CheckWithinBounds&>(msg);
			asked.push_back(bounds);
			bounds.bInBounds = answer->inBounds;
			bounds.wasAbleToCheckBounds = answer->able;
			bounds.altMessage = answer->message;
			return true;
		});
		return object;
	};
	Answer far{ false, true, u"far" };
	Answer nearUnable{ false, false, u"unable" };
	Answer near{ false, true, u"__DONT_DISPLAY_DIALOG__" };
	make(10413, 0x1000000000009102LL, NiPoint3(1.0f, 0.0f, 0.0f), &nearUnable);
	make(10413, 0x1000000000009104LL, NiPoint3(50.0f, 0.0f, 0.0f), nullptr); // answers nothing
	// Only one that could not check and one that did not answer: fails, the silent one's empty reason
	EXPECT_FALSE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, CAR, &reason));
	EXPECT_EQ(reason, u"");
	asked.clear();
	make(10413, 0x1000000000009101LL, NiPoint3(100.0f, 0.0f, 0.0f), &far);
	make(6475, 0x1000000000009103LL, NiPoint3(10.0f, 0.0f, 0.0f), &near);

	const auto packets = Capture([&] {
		EXPECT_FALSE(PreconditionExpression(std::to_string(withinShape)).Check(player.get(), PreconditionContext::None, true, CAR));
	});
	ASSERT_EQ(asked.size(), 3u);
	for (const auto& bounds : asked) {
		EXPECT_EQ(bounds.point, player->GetPosition());
		EXPECT_EQ(bounds.requestingObj, CAR);
		EXPECT_EQ(bounds.halfExtents, NiPoint3(1.0f, 1.0f, 1.0f));
	}
	const auto failed = SentGameMessages<GameMessages::NotifyClientFailedPrecondition>(packets);
	ASSERT_EQ(failed.size(), 1u);
	EXPECT_EQ(failed[0].preconditionID, static_cast<int32_t>(withinShape));
	EXPECT_EQ(failed[0].failedReason, u"__DONT_DISPLAY_DIALOG__");

	// A silent object nearer than every answer gives its empty reason
	make(10413, 0x1000000000009105LL, NiPoint3(2.0f, 0.0f, 0.0f), nullptr);
	reason = u"unchanged";
	EXPECT_FALSE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, CAR, &reason));
	EXPECT_EQ(reason, u"");

	// One in bounds passes, wherever it is
	far.inBounds = true;
	EXPECT_TRUE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, CAR));
}

// Objects that really check the bounds (the point inside the box of the half extents around them): one in bounds and
// one out
TEST_F(PreconditionCheckTests, WithinShapeTakesTheObjectThatHasThePlayerInBounds) {
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	constexpr LOT PAD = 4500;
	const auto withinShape = Row(PreconditionType::WithinShape, std::to_string(PAD), 0, 255);
	CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(PAD), 0);
	const auto make = [&](const LWOOBJID id, const NiPoint3& position) {
		EntityInfo objectInfo = info;
		objectInfo.lot = PAD;
		objectInfo.pos = position;
		auto* const object = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, id);
		PlaceAt(*object, position);
		object->RegisterMsg(MessageType::Game::CHECK_WITHIN_BOUNDS, [object](GameMessages::GameMsg& msg) {
			auto& bounds = static_cast<GameMessages::CheckWithinBounds&>(msg);
			const auto offset = bounds.point - object->GetPosition();
			bounds.bInBounds = std::abs(offset.x) <= bounds.halfExtents.x && std::abs(offset.y) <= bounds.halfExtents.y &&
				std::abs(offset.z) <= bounds.halfExtents.z;
			if (!bounds.bInBounds) bounds.altMessage = u"TOO_FAR";
			return true;
		});
	};
	make(0x1000000000009201LL, NiPoint3(4.0f, 0.0f, 0.0f));
	std::u16string reason;
	EXPECT_FALSE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, LWOOBJID_EMPTY, &reason));
	EXPECT_EQ(reason, u"TOO_FAR");
	make(0x1000000000009202LL, NiPoint3(0.5f, 0.0f, -0.5f));
	EXPECT_TRUE(Preconditions::Check(player.get(), withinShape, PreconditionContext::None, LWOOBJID_EMPTY));
}

// A non-equipment item whose preconditions fail: the failed precondition notice is all that is sent (no use result,
// no requirements response)
TEST_F(PreconditionCheckTests, AFailedItemUseSendsOnlyTheNotice) {
	constexpr LOT TOKEN = 6195;
	const auto needsBricks = Row(PreconditionType::HasItem, "6194", 5, 255);
	const auto componentID = static_cast<uint32_t>(96000 + TOKEN);
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(TOKEN), componentID);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(TOKEN), componentID);
	CDItemComponent component{};
	component.id = componentID;
	component.stackSize = 10;
	component.reqPrecondition = std::to_string(needsBricks);
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	// A package, which would be opened
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::PACKAGE) << 32 | static_cast<uint64_t>(TOKEN), componentID);
	auto& packages = CDClientManager::GetEntriesMutable<CDPackageComponentTable>();
	packages.push_back({ componentID, 0, 0 });
	auto* const bag = inventory->GetInventory(eInventoryType::ITEMS);
	auto* const token = new Item(nextId++, TOKEN, bag, static_cast<uint32_t>(bag->GetItems().size()), 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);

	const auto packets = Capture([&] { token->UseNonEquip(token); });
	const auto ids = SentGameMessageIds(packets);
	ASSERT_EQ(ids.size(), 1u);
	EXPECT_EQ(ids[0], MessageType::Game::NOTIFY_CLIENT_FAILED_PRECONDITION);
	EXPECT_EQ(token->GetCount(), 1u);
	packages.pop_back();
}
