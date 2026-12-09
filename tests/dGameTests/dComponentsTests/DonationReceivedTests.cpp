#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DonationVendorComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "SimplePhysicsComponent.h"
#include "ObjectMessages.h"
#include "VendorMessages.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The donation window's messages a client sends: the vendor's ones are heard from the player using it, the player's
// own from that player
class DonationReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LOT BRICK = 1001;
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER = 0x1000000000000002LL;
	static constexpr LWOOBJID VENDOR = 0x0000400000000100LL;
	static constexpr LWOOBJID OTHER_VENDOR = 0x0000400000000101LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> vendor;
	std::unique_ptr<Entity> otherVendor;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	InventoryComponent* inventory{};
	CharacterComponent* characterComponent{};
	LWOOBJID nextId = 0x7000;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		for (const auto* const table : { "LootMatrix", "LootTable", "VendorComponent" }) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + " (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER);");
		}
		const auto componentID = static_cast<uint32_t>(96000 + BRICK);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(BRICK), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(BRICK), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 999;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);

		info.lot = 1;
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->InitializeStatisticsFromString("");
		player->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 100.0f, 0.0f, 100.0f });

		other = std::make_unique<Entity>(OTHER, info);
		other->AddComponent<InventoryComponent>(-1);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), ClientAddress())->InitializeStatisticsFromString("");
		other->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 100.0f, 0.0f, 100.0f });

		info.lot = 6000;
		vendor = MakeVendor(VENDOR);
		otherVendor = MakeVendor(OTHER_VENDOR);
		for (auto* const entity : { player.get(), other.get(), vendor.get(), otherVendor.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { PLAYER, OTHER, VENDOR, OTHER_VENDOR }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		vendor.reset();
		otherVendor.reset();
		player.reset();
		other.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> MakeVendor(const LWOOBJID id) {
		auto entity = std::make_unique<Entity>(id, info);
		entity->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 105.0f, 0.0f, 100.0f });
		entity->AddComponent<DonationVendorComponent>(-1);
		return entity;
	}

	Item* Give(const eInventoryType type, const uint32_t slot, const uint32_t count = 1) {
		return new Item(nextId++, BRICK, inventory->GetInventory(type), slot, count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	// The player uses the vendor, as the client's use of it opens the donation window
	void Use(Entity& target, Entity& user) {
		GameMessages::RequestUse use;
		use.object = target.GetObjectID();
		GameMessages::RequestUseEvent event(use, user);
		event.sysAddr = ClientAddress();
		event.sender = &user;
		target.HandleMsg(event);
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	template<typename Msg>
	bool DeliverInternal(Msg msg, Entity& target) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		return target.HandleMsg(event);
	}
};

// Giving an item needs the vendor to have been used by the player who gives
TEST_F(DonationReceivedTests, AnItemIsGivenOnlyToTheVendorThePlayerUses) {
	auto* const brick = Give(eInventoryType::BRICKS, 0, 5);
	GameMessages::AddDonationItem add;
	add.itemObjID = brick->GetId();
	add.count = 2;

	// not used yet
	EXPECT_FALSE(Deliver(add, *vendor, player.get()));
	Use(*vendor, *player);
	EXPECT_EQ(characterComponent->GetCurrentInteracting(), VENDOR);

	// another player (who has not used it), nobody, the server's own send
	EXPECT_FALSE(Deliver(add, *vendor, other.get()));
	EXPECT_FALSE(Deliver(add, *vendor, nullptr));
	EXPECT_FALSE(DeliverInternal(add, *vendor));
	// the vendor the player is not using
	EXPECT_FALSE(Deliver(add, *otherVendor, player.get()));
	// the player stands too far from the vendor
	player->SetPosition({ 500.0f, 0.0f, 500.0f });
	EXPECT_FALSE(Deliver(add, *vendor, player.get()));
	player->SetPosition({ 100.0f, 0.0f, 100.0f });

	EXPECT_EQ(inventory->GetInventory(eInventoryType::DONATION)->GetLotCount(BRICK), 0u);
	EXPECT_TRUE(Deliver(add, *vendor, player.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::DONATION)->GetLotCount(BRICK), 2u);
	// nothing but the player's own item: another player's item id finds nothing in the player's inventory
	GameMessages::AddDonationItem foreign = add;
	foreign.itemObjID = 0xdead;
	EXPECT_TRUE(Deliver(foreign, *vendor, player.get()));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::DONATION)->GetLotCount(BRICK), 2u);
}

// Taking back needs the same, and only what is in the player's donation inventory
TEST_F(DonationReceivedTests, OnlyWhatThePlayerGaveIsTakenBack) {
	auto* const given = Give(eInventoryType::DONATION, 0, 3);
	auto* const kept = Give(eInventoryType::ITEMS, 0, 3);
	GameMessages::RemoveDonationItem remove;
	remove.count = 3;
	remove.itemObjID = given->GetId();

	EXPECT_FALSE(Deliver(remove, *vendor, player.get())); // not used yet
	Use(*vendor, *player);
	EXPECT_FALSE(Deliver(remove, *vendor, other.get()));
	EXPECT_FALSE(Deliver(remove, *vendor, nullptr));
	EXPECT_FALSE(Deliver(remove, *otherVendor, player.get()));
	EXPECT_FALSE(DeliverInternal(remove, *vendor));

	// an item that is not in the donation inventory stays where it is
	auto notGiven = remove;
	notGiven.itemObjID = kept->GetId();
	EXPECT_FALSE(Deliver(notGiven, *vendor, player.get()));
	EXPECT_EQ(inventory->FindItemById(kept->GetId())->GetInventory()->GetType(), eInventoryType::ITEMS);
	// more than was given
	auto tooMany = remove;
	tooMany.count = 4;
	EXPECT_FALSE(Deliver(tooMany, *vendor, player.get()));

	EXPECT_TRUE(Deliver(remove, *vendor, player.get()));
	EXPECT_TRUE(inventory->GetInventory(eInventoryType::DONATION)->GetItems().empty());
	EXPECT_EQ(inventory->GetInventory(eInventoryType::BRICKS)->GetLotCount(BRICK), 3u);
}

// Cancelling gives the player their own donation back, from the player the message is for
TEST_F(DonationReceivedTests, CancellingReturnsThePlayersOwnDonation) {
	Give(eInventoryType::DONATION, 0, 4);
	Use(*vendor, *player);
	GameMessages::CancelDonationOnPlayer cancel;

	// another player addressing the player, nobody, another player addressing themselves
	EXPECT_FALSE(Deliver(cancel, *player, other.get()));
	EXPECT_FALSE(Deliver(cancel, *player, nullptr));
	EXPECT_EQ(inventory->GetInventory(eInventoryType::DONATION)->GetItems().size(), 1u);
	EXPECT_EQ(characterComponent->GetCurrentInteracting(), VENDOR);

	EXPECT_TRUE(Deliver(cancel, *player, player.get()));
	EXPECT_TRUE(inventory->GetInventory(eInventoryType::DONATION)->GetItems().empty());
	EXPECT_EQ(inventory->GetInventory(eInventoryType::BRICKS)->GetLotCount(BRICK), 4u);
	EXPECT_EQ(characterComponent->GetCurrentInteracting(), LWOOBJID_EMPTY);
}

// Confirming gives the donation to the vendor the player uses, from the player the message is for
TEST_F(DonationReceivedTests, ConfirmingNeedsAVendorInUseAndThePlayerHimself) {
	GameMessages::ConfirmDonationOnPlayer confirm;
	// no vendor in use
	EXPECT_FALSE(Deliver(confirm, *player, player.get()));
	Use(*vendor, *player);
	EXPECT_FALSE(Deliver(confirm, *player, other.get()));
	EXPECT_FALSE(Deliver(confirm, *player, nullptr));
	// the object in use is no donation vendor
	characterComponent->SetCurrentInteracting(PLAYER);
	EXPECT_FALSE(Deliver(confirm, *player, player.get()));
}
