#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDTamingBuildPuzzleTable.h"
#include "EntityManager.h"
#include "Entity.h"
#include "PetComponent.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "CDComponentsRegistryTable.h"
#include "PetControlComponent.h"
#include "EffectsMessages.h"
#include "PetMessages.h"
#include "PlayerPetTamingComponent.h"
#include "eReplicaComponentType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The player's pet components: the client's own player has them (types 87 and 34), and nothing of them is in a construction
class PlayerPetComponentsTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(PlayerPetComponentsTests, TheComponentsAreTheClientsTypesAndSendNothing) {
	EXPECT_EQ(static_cast<uint32_t>(PlayerPetTamingComponent::ComponentType), 87u);
	EXPECT_EQ(static_cast<uint32_t>(PetControlComponent::ComponentType), 34u);

	Entity player(0x1000000000000001LL, info);
	auto* const taming = player.AddComponent<PlayerPetTamingComponent>(-1);
	auto* const control = player.AddComponent<PetControlComponent>(-1);
	EXPECT_EQ(player.GetComponent<PlayerPetTamingComponent>(), taming);
	EXPECT_EQ(player.GetComponent<PetControlComponent>(), control);

	for (auto* const component : { static_cast<Component*>(taming), static_cast<Component*>(control) }) {
		RakNet::BitStream bitStream;
		component->Serialize(bitStream, true);
		EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 0u);
	}
}

// The pet messages a client sends: the taming minigame's to the player that is taming, the despawn to the owner's player,
// the commands to the pet of the player that owns it
class PlayerPetReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID TAMER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER = 0x1000000000000002LL;
	static constexpr LWOOBJID PET = 0x0000400000000100LL;
	static constexpr LOT PET_LOT = 3261;
	static constexpr float TIME_LIMIT = 42.0f;

	std::unique_ptr<Entity> tamer;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> pet;
	PetComponent* petComponent{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDTamingBuildPuzzle puzzle{};
		puzzle.puzzleModelLot = PET_LOT;
		puzzle.timeLimit = TIME_LIMIT;
		CDClientManager::GetEntriesMutable<CDTamingBuildPuzzleTable>().insert_or_assign(PET_LOT, puzzle);

		info.lot = 1;
		tamer = MakePlayer(TAMER);
		other = MakePlayer(OTHER);
		info.lot = PET_LOT;
		pet = std::make_unique<Entity>(PET, info);
		petComponent = pet->AddComponent<PetComponent>(1);
		for (auto* const entity : { tamer.get(), other.get(), pet.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { TAMER, OTHER, PET }) Game::entityManager->_removeEntity(id);
		pet.reset();
		tamer.reset();
		other.reset();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> MakePlayer(const LWOOBJID id) {
		auto player = std::make_unique<Entity>(id, info);
		player->AddComponent<PlayerPetTamingComponent>(-1);
		player->AddComponent<PetControlComponent>(-1);
		return player;
	}

	void SetTaming(const LWOOBJID who) {
		petComponent->m_Tamer = who;
		Game::entityManager->GetEntity(who)->GetComponent<PlayerPetTamingComponent>()->SetTamingPet(PET);
	}

	void SetOut(const LWOOBJID owner) {
		petComponent->m_Owner = owner;
		Game::entityManager->GetEntity(owner)->GetComponent<PetControlComponent>()->SetActivePet(PET);
	}

	void ClearTaming() {
		if (auto* const taming = Game::entityManager->GetEntity(petComponent->m_Tamer)->GetComponent<PlayerPetTamingComponent>()) taming->ClearTamingPet(PET);
		petComponent->m_Tamer = LWOOBJID_EMPTY;
	}

	bool IsDespawning() const { return petComponent->m_Despawning; }

	void SetDatabaseId(const LWOOBJID id) { petComponent->m_DatabaseId = id; }

	float Timer() const { return petComponent->m_Timer; }
	bool IsTamedBy(const LWOOBJID who) const { return petComponent->m_Tamer == who; }
	bool IsOut(const LWOOBJID owner) const {
		return Game::entityManager->GetEntity(owner)->GetComponent<PetControlComponent>()->GetActivePet() == petComponent;
	}

	// Delivers a message to `target` as a client sending it as `sender` (nullptr: an address with no player)
	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	// A send of the server's own
	template<typename Msg>
	bool DeliverInternal(Msg msg, Entity& target) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		return target.HandleMsg(event);
	}
};

// Only the player that is taming a pet is heard, and only for their own player
TEST_F(PlayerPetReceivedTests, TheTamingMessagesAreHeardOnlyFromThePlayerTamingThePet) {
	GameMessages::StartServerPetMinigameTimer start;
	GameMessages::PetTamingTryBuild tryBuild;
	GameMessages::NotifyTamingBuildSuccess success;
	GameMessages::ClientExitTamingMinigame exit;

	// nobody is taming: nothing to act on, for anyone
	EXPECT_FALSE(Deliver(start, *tamer, tamer.get()));
	EXPECT_FALSE(Deliver(tryBuild, *tamer, tamer.get()));
	EXPECT_FALSE(Deliver(success, *tamer, tamer.get()));
	EXPECT_FALSE(Deliver(exit, *tamer, tamer.get()));

	SetTaming(TAMER);

	// another player addressing the tamer, a player addressing themselves who is not taming, an address with no player
	for (auto* const sender : { other.get(), static_cast<Entity*>(nullptr) }) {
		EXPECT_FALSE(Deliver(start, *tamer, sender));
		EXPECT_FALSE(Deliver(tryBuild, *tamer, sender));
		EXPECT_FALSE(Deliver(success, *tamer, sender));
		EXPECT_FALSE(Deliver(exit, *tamer, sender));
	}
	EXPECT_FALSE(Deliver(start, *other, other.get()));
	EXPECT_FALSE(Deliver(exit, *other, other.get()));
	EXPECT_EQ(Timer(), 0.0f);
	EXPECT_TRUE(IsTamedBy(TAMER));

	// the tamer
	EXPECT_TRUE(Deliver(start, *tamer, tamer.get()));
	EXPECT_EQ(Timer(), TIME_LIMIT);
	EXPECT_TRUE(Deliver(tryBuild, *tamer, tamer.get()));
	EXPECT_TRUE(Deliver(success, *tamer, tamer.get()));
	auto sent = Capture([&] { EXPECT_TRUE(Deliver(exit, *tamer, tamer.get())); });
	EXPECT_FALSE(SentGameMessages<GameMessages::NotifyPetTamingMinigame>(sent).empty());
	EXPECT_FALSE(IsTamedBy(TAMER)); // the minigame ended
	EXPECT_EQ(tamer->GetComponent<PlayerPetTamingComponent>()->GetTamingPet(), nullptr);
	EXPECT_FALSE(Deliver(exit, *tamer, tamer.get()));
}

// The pet is named by its tamer, or its owner when it is out, never by another player
TEST_F(PlayerPetReceivedTests, OnlyTheTamerOrTheOwnerNamesThePet) {
	GameMessages::RequestSetPetName name;
	name.name = u"Rex";

	EXPECT_FALSE(Deliver(name, *tamer, tamer.get())); // no pet
	SetTaming(TAMER);
	EXPECT_FALSE(Deliver(name, *tamer, other.get()));
	EXPECT_FALSE(Deliver(name, *tamer, nullptr));
	EXPECT_FALSE(Deliver(name, *other, other.get()));
	EXPECT_TRUE(Deliver(name, *tamer, tamer.get()));
	ClearTaming();

	SetOut(TAMER);
	EXPECT_FALSE(Deliver(name, *tamer, other.get()));
	EXPECT_FALSE(Deliver(name, *other, other.get()));
}

// The pet that is out is sent away only by its owner, through the owner's own player
TEST_F(PlayerPetReceivedTests, OnlyTheOwnerSendsThePetAway) {
	GameMessages::DespawnPet despawn;
	despawn.bDeletePet = false;

	// no pet is out: the client is told it has none (nothing for another player's send)
	EXPECT_FALSE(Deliver(despawn, *tamer, other.get()));
	auto none = Capture([&] { EXPECT_TRUE(Deliver(despawn, *tamer, tamer.get())); });
	const auto forgotten = SentGameMessages<GameMessages::RegisterPetID>(none);
	ASSERT_EQ(forgotten.size(), 1u);
	EXPECT_EQ(forgotten[0].target, TAMER);
	EXPECT_EQ(forgotten[0].objID, LWOOBJID_EMPTY);

	SetOut(TAMER);
	// another player addressing the owner, an address with no player, the other player addressing themselves
	EXPECT_FALSE(Deliver(despawn, *tamer, other.get()));
	EXPECT_FALSE(Deliver(despawn, *tamer, nullptr));
	// (the other player has no pet out themselves: they are told so, and the owner's pet stays)
	EXPECT_TRUE(Deliver(despawn, *other, other.get()));
	EXPECT_TRUE(IsOut(TAMER));
	EXPECT_FALSE(IsDespawning());

	auto sent = Capture([&] { EXPECT_TRUE(Deliver(despawn, *tamer, tamer.get())); });
	EXPECT_FALSE(IsOut(TAMER));
	EXPECT_TRUE(IsDespawning());
	const auto registered = SentGameMessages<GameMessages::RegisterPetID>(sent);
	ASSERT_EQ(registered.size(), 1u);
	EXPECT_EQ(registered[0].objID, LWOOBJID_EMPTY); // the client forgets the pet
}

// A pet is commanded by its owner; a wild pet has no owner and nothing to do
TEST_F(PlayerPetReceivedTests, OnlyTheOwnerCommandsThePet) {
	GameMessages::CommandPet emote;
	emote.iPetCommandType = 1;
	emote.iTypeID = 115;

	// a wild pet: taken, nothing happens, whoever sends it
	auto sent = Capture([&] {
		EXPECT_TRUE(Deliver(emote, *pet, tamer.get()));
		EXPECT_TRUE(Deliver(emote, *pet, other.get()));
	});
	EXPECT_TRUE(sent.empty());
	EXPECT_FALSE(Deliver(emote, *pet, nullptr));

	SetOut(TAMER);
	EXPECT_FALSE(Deliver(emote, *pet, other.get()));
	EXPECT_FALSE(Deliver(emote, *pet, nullptr));
	sent = Capture([&] { EXPECT_FALSE(Deliver(emote, *pet, other.get())); });
	EXPECT_TRUE(sent.empty());

	sent = Capture([&] { EXPECT_TRUE(Deliver(emote, *pet, tamer.get())); });
	const auto played = SentGameMessages<GameMessages::EmotePlayed>(sent);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].target, TAMER);
	EXPECT_EQ(played[0].emoteID, 115);

	// the server's own command is not a client's: no sender needed
	sent = Capture([&] { EXPECT_TRUE(DeliverInternal(emote, *pet)); });
	EXPECT_EQ(SentGameMessages<GameMessages::EmotePlayed>(sent).size(), 1u);
}

// The pet that is out is kept by its owner's pet control, and only theirs
TEST_F(PlayerPetReceivedTests, TheActivePetIsTheOwnersOnly) {
	auto* const ownerControl = tamer->GetComponent<PetControlComponent>();
	auto* const otherControl = other->GetComponent<PetControlComponent>();
	EXPECT_EQ(ownerControl->GetActivePet(), nullptr);

	SetOut(TAMER);
	EXPECT_EQ(ownerControl->GetActivePet(), petComponent);
	EXPECT_EQ(PetComponent::GetActivePet(TAMER), petComponent);
	EXPECT_EQ(otherControl->GetActivePet(), nullptr);
	EXPECT_EQ(PetComponent::GetActivePet(OTHER), nullptr);

	// despawned: no pet is out
	petComponent->Deactivate();
	EXPECT_EQ(ownerControl->GetActivePet(), nullptr);
	EXPECT_EQ(otherControl->GetActivePet(), nullptr);
}

// Summoning another pet: the old pet going away later does not take the new one's place
TEST_F(PlayerPetReceivedTests, AnOldPetGoingAwayKeepsTheNewOneOut) {
	constexpr LWOOBJID SECOND = PET + 1;
	info.lot = PET_LOT;
	Entity second(SECOND, info);
	auto* const secondPet = second.AddComponent<PetComponent>(1);
	Game::entityManager->_addEntity(&second);

	auto* const control = tamer->GetComponent<PetControlComponent>();
	SetOut(TAMER);
	control->SetActivePet(SECOND);
	EXPECT_EQ(control->GetActivePet(), secondPet);
	petComponent->Deactivate();
	EXPECT_EQ(control->GetActivePet(), secondPet);

	// the pet that is out is gone from the zone: none is out
	Game::entityManager->_removeEntity(SECOND);
	EXPECT_EQ(control->GetActivePet(), nullptr);
}

// The owner leaves the zone with their pet out: the pet's despawn finds no owner, and the other player is untouched
TEST_F(PlayerPetReceivedTests, AnOwnerLeavingWithThePetOutLeavesNothingBehind) {
	SetOut(TAMER);
	Game::entityManager->_removeEntity(TAMER);
	tamer.reset();
	EXPECT_EQ(PetComponent::GetActivePet(TAMER), nullptr);
	petComponent->Deactivate();
	EXPECT_EQ(other->GetComponent<PetControlComponent>()->GetActivePet(), nullptr);
}

// The owner's pet control sends the pet that is out back; with none out nothing happens
TEST_F(PlayerPetReceivedTests, DespawnSendsThePetThatIsOutBack) {
	auto* const control = tamer->GetComponent<PetControlComponent>();
	control->DespawnPet();
	EXPECT_FALSE(IsDespawning());

	SetOut(TAMER);
	control->DespawnPet();
	EXPECT_TRUE(IsDespawning());
	EXPECT_EQ(control->GetActivePet(), nullptr);
}

// Using the item of the pet that is out only sends it back
TEST_F(PlayerPetReceivedTests, SummoningThePetThatIsOutSendsItBack) {
	constexpr LWOOBJID PET_DB_ID = 1152921510000000001LL;
	CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(1, 0);
	auto* const inventory = tamer->AddComponent<InventoryComponent>(-1);
	auto* const models = inventory->GetInventory(eInventoryType::MODELS);
	auto* const item = new Item(0x2000000000000001LL, PET_LOT, models, 0, 1, false, {}, LWOOBJID_EMPTY, PET_DB_ID, eLootSourceType::NONE);
	SetDatabaseId(PET_DB_ID);
	SetOut(TAMER);

	const auto entitiesBefore = Game::entityManager->GetEntitiesByLOT(PET_LOT).size();
	tamer->GetComponent<PetControlComponent>()->SpawnPet(item);
	EXPECT_TRUE(IsDespawning());
	EXPECT_EQ(tamer->GetComponent<PetControlComponent>()->GetActivePet(), nullptr);
	EXPECT_EQ(Game::entityManager->GetEntitiesByLOT(PET_LOT).size(), entitiesBefore); // no new pet
}

// Two players taming two pets: each player's taming is their own, and one ending leaves the other's
TEST_F(PlayerPetReceivedTests, TwoPlayersTameDifferentPets) {
	constexpr LWOOBJID SECOND = PET + 1;
	info.lot = PET_LOT;
	Entity second(SECOND, info);
	auto* const secondPet = second.AddComponent<PetComponent>(1);
	Game::entityManager->_addEntity(&second);

	auto* const tamerTaming = tamer->GetComponent<PlayerPetTamingComponent>();
	auto* const otherTaming = other->GetComponent<PlayerPetTamingComponent>();
	SetTaming(TAMER);
	otherTaming->SetTamingPet(SECOND);
	EXPECT_EQ(tamerTaming->GetTamingPet(), petComponent);
	EXPECT_EQ(otherTaming->GetTamingPet(), secondPet);
	EXPECT_EQ(PetComponent::GetTamingPet(TAMER), petComponent);
	EXPECT_EQ(PetComponent::GetTamingPet(OTHER), secondPet);

	// the tamer leaves the minigame: the other player is still taming theirs
	GameMessages::ClientExitTamingMinigame exit;
	EXPECT_TRUE(Deliver(exit, *tamer, tamer.get()));
	EXPECT_EQ(tamerTaming->GetTamingPet(), nullptr);
	EXPECT_EQ(otherTaming->GetTamingPet(), secondPet);

	// a pet that is not theirs ending changes nothing
	otherTaming->ClearTamingPet(PET);
	EXPECT_EQ(otherTaming->GetTamingPet(), secondPet);

	Game::entityManager->_removeEntity(SECOND);
	EXPECT_EQ(otherTaming->GetTamingPet(), nullptr); // gone from the zone
}

// The tamer leaves the zone mid-taming: nothing of it is left with the other player
TEST_F(PlayerPetReceivedTests, ATamerLeavingMidTamingLeavesNothingBehind) {
	SetTaming(TAMER);
	Game::entityManager->_removeEntity(TAMER);
	tamer.reset();
	EXPECT_EQ(PetComponent::GetTamingPet(TAMER), nullptr);
	EXPECT_EQ(other->GetComponent<PlayerPetTamingComponent>()->GetTamingPet(), nullptr);
	GameMessages::ClientExitTamingMinigame exit;
	EXPECT_FALSE(Deliver(exit, *other, other.get()));
}
