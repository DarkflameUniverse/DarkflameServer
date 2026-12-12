// A possessed object's skill set (SkillSets), as the client's skill component uses one: mounting tells the rider's
// client the set (UseSkillSet), and once the client has taken the possession (AcknowledgePossession) the possessed
// object gets the set's skills from the skill set in the set's action bar slots (AddSkill), so its client can cast
// them and the server takes those casts. Dismounting takes them away again (RemoveSkill, UseSkillSet remove).
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDSkillSetsTable.h"
#include "CDBehaviorParameterTable.h"
#include "CDBehaviorTemplateTable.h"
#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "MountBehavior.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "SkillComponent.h"
#include "SkillMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

class SkillSetTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x100000000000000DLL;
	static constexpr LWOOBJID MOUNT = 0x1000000000000050LL;
	static constexpr LOT MINI_CATAPULT = 16884;
	static constexpr int32_t POSSESSABLE_COMPONENT = 15; // skill set 7

	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> mount;
	PossessorComponent* possessor{};
	SkillComponent* playerSkills{};
	SkillComponent* mountSkills{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
			"SkillSets (id INTEGER, slot1 INTEGER, slot2 INTEGER, slot3 INTEGER, slot4 INTEGER, priority REAL, description TEXT)",
			"BehaviorTemplate (behaviorID INTEGER, templateID INTEGER, effectID INTEGER, effectHandle TEXT)",
			"BehaviorParameter (behaviorID INTEGER, parameterID TEXT, value REAL)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		CDClientDatabase::ExecuteDML("INSERT INTO PossessableComponent VALUES (15, 1, 1, 7), (5, 1, 1, 1);");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillSets VALUES (7, 1737, 1348, NULL, 1648, 100.0, ''), (5, 1655, NULL, NULL, NULL, 100.0, 'catapult'), (1, 1657, NULL, NULL, 1648, 100.0, 'TEST horse mount');");
		CDSkillSetsTable::Instance().LoadValuesFromDatabase();
		// The dismount skill's Mount behavior (mount 0), and one with mount 1
		CDClientDatabase::ExecuteDML("INSERT INTO BehaviorTemplate VALUES (990801, 64, 0, ''), (990802, 64, 0, '');");
		CDClientDatabase::ExecuteDML("INSERT INTO BehaviorParameter VALUES (990801, 'mount', 0), (990802, 'mount', 1);");
		CDClientManager::GetTable<CDBehaviorTemplateTable>()->LoadValuesFromDatabase();
		CDClientManager::GetTable<CDBehaviorParameterTable>()->LoadValuesFromDatabase();
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(1), 0);
		registry.insert_or_assign(static_cast<uint64_t>(MINI_CATAPULT), 0);

		info.lot = 1;
		character = std::make_unique<Character>(1, nullptr);
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		playerSkills = player->AddComponent<SkillComponent>(-1);
		possessor = player->AddComponent<PossessorComponent>(-1);
		info.lot = MINI_CATAPULT;
		mount = std::make_unique<Entity>(MOUNT, info);
		mountSkills = mount->AddComponent<SkillComponent>(-1);
		mount->AddComponent<PossessableComponent>(POSSESSABLE_COMPONENT)->LoadDataFromTemplate();
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(mount.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(MOUNT);
		Game::entityManager->_removeEntity(PLAYER);
		mount.reset();
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		CDClientDatabase::Disconnect();
		TearDownDependencies();
	}

	// The player's client took the possession
	std::vector<CapturedPacket> Acknowledge() {
		GameMessages::AcknowledgePossession ack;
		ack.target = PLAYER;
		ack.possessedObjID = MOUNT;
		GameMessages::NetGameMsgEvent<GameMessages::AcknowledgePossession> event(ack);
		event.sysAddr = ClientAddress();
		event.sender = player.get();
		return Capture([&] { player->HandleMsg(event); });
	}
};

TEST_F(SkillSetTests, MountingTellsTheRiderTheSet) {
	const auto sent = Capture([&] { possessor->Mount(mount.get()); });
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_EQ(sets[0].target, PLAYER);
	EXPECT_EQ(sets[0].possessedId, MOUNT);
	EXPECT_EQ(sets[0].setId, 7);
	EXPECT_FALSE(sets[0].bRemove);
	// The skills wait for the client to take the possession
	EXPECT_TRUE(SentGameMessages<GameMessages::AddSkill>(sent).empty());
	EXPECT_EQ(playerSkills->GetSkillSetID(), 7);
	EXPECT_EQ(playerSkills->GetSkillSetPossessedID(), MOUNT);
	EXPECT_FALSE(mountSkills->IsClientSkill(1737));
}

TEST_F(SkillSetTests, TheAcknowledgedPossessionGetsTheSkillsInTheirSlots) {
	possessor->Mount(mount.get());
	const auto sent = Acknowledge();
	const auto added = SentGameMessages<GameMessages::AddSkill>(sent);
	ASSERT_EQ(added.size(), 3u);
	// slot1 is the primary slot, slot2 the head's, slot4 the neck's (slot3 is empty)
	const std::vector<std::pair<int32_t, BehaviorSlot>> expected = { { 1737, BehaviorSlot::Primary }, { 1348, BehaviorSlot::Head }, { 1648, BehaviorSlot::Neck } };
	for (size_t i = 0; i < added.size(); i++) {
		EXPECT_EQ(added[i].target, MOUNT);
		EXPECT_EQ(added[i].skillID, static_cast<uint32_t>(expected[i].first));
		EXPECT_EQ(added[i].slotID, expected[i].second);
		EXPECT_TRUE(added[i].bFromSkillSet);
		EXPECT_FALSE(added[i].temporary);
	}
	EXPECT_TRUE(mountSkills->IsClientSkill(1737));
	EXPECT_TRUE(mountSkills->IsClientSkill(1648));
	EXPECT_FALSE(mountSkills->IsClientSkill(1655));
	// The player itself gets none of them
	EXPECT_FALSE(playerSkills->IsClientSkill(1737));

	// A second acknowledgement gives nothing more
	EXPECT_TRUE(SentGameMessages<GameMessages::AddSkill>(Acknowledge()).empty());
}

// The AddSkill bytes for a skill set skill: no weight, from the set, no cast type, time or count, the skill, the slot,
// not temporary
TEST_F(SkillSetTests, TheAddSkillBytes) {
	possessor->Mount(mount.get());
	const auto sent = Acknowledge();
	ASSERT_FALSE(sent.empty());
	GameMessages::AddSkill expected;
	expected.target = MOUNT;
	expected.bFromSkillSet = true;
	expected.skillID = 1737;
	expected.slotID = BehaviorSlot::Primary;
	expected.temporary = false;
	EXPECT_PACKET_EQ(FromCapture(sent[0]), StructPacket(expected));

	RakNet::BitStream payload;
	expected.Serialize(payload);
	// 0 (weight), 1 (from set), 0, 0, 0, the skill (32 bits), 1 and the slot (32 bits), 0 (temporary)
	EXPECT_EQ(payload.GetNumberOfBitsUsed(), 5u + 32u + 1u + 32u + 1u);
}

TEST_F(SkillSetTests, DismountingTakesTheSkillsAway) {
	possessor->Mount(mount.get());
	Acknowledge();
	const auto sent = Capture([&] { possessor->Dismount(mount.get()); });
	const auto removed = SentGameMessages<GameMessages::RemoveSkill>(sent);
	ASSERT_EQ(removed.size(), 3u);
	for (const auto& remove : removed) {
		EXPECT_EQ(remove.target, MOUNT);
		EXPECT_TRUE(remove.bFromSkillSet);
	}
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_TRUE(sets[0].bRemove);
	EXPECT_EQ(sets[0].setId, 7);
	EXPECT_EQ(sets[0].possessedId, MOUNT);
	EXPECT_FALSE(mountSkills->IsClientSkill(1737));
	EXPECT_EQ(playerSkills->GetSkillSetID(), 0);
}

// Dismounting before the client took the possession: no skills to take away, the set still goes
TEST_F(SkillSetTests, DismountingBeforeTheAcknowledgement) {
	possessor->Mount(mount.get());
	const auto sent = Capture([&] { possessor->Dismount(mount.get()); });
	EXPECT_TRUE(SentGameMessages<GameMessages::RemoveSkill>(sent).empty());
	ASSERT_EQ(SentGameMessages<GameMessages::UseSkillSet>(sent).size(), 1u);
	// A late acknowledgement gives nothing
	EXPECT_TRUE(SentGameMessages<GameMessages::AddSkill>(Acknowledge()).empty());
}

// A set given while another is in use replaces it
TEST_F(SkillSetTests, ANewSetReplacesTheOld) {
	possessor->SetPossessable(MOUNT);
	playerSkills->UseSkillSet(7, MOUNT);
	Acknowledge();
	const auto sent = Capture([&] { playerSkills->UseSkillSet(5, MOUNT); });
	EXPECT_EQ(SentGameMessages<GameMessages::RemoveSkill>(sent).size(), 3u);
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 2u);
	EXPECT_TRUE(sets[0].bRemove);
	EXPECT_EQ(sets[0].setId, 7);
	EXPECT_FALSE(sets[1].bRemove);
	EXPECT_EQ(sets[1].setId, 5);
	const auto added = SentGameMessages<GameMessages::AddSkill>(Acknowledge());
	ASSERT_EQ(added.size(), 1u);
	EXPECT_EQ(added[0].skillID, 1655u);
	EXPECT_TRUE(mountSkills->IsClientSkill(1655));
	EXPECT_FALSE(mountSkills->IsClientSkill(1737));
}

// The test horse (LOT 14535, possessable 5, skill set 1): its gallop on the primary slot, the dismount on the neck's
TEST_F(SkillSetTests, TheHorse) {
	info.lot = 14535;
	Entity horse(MOUNT + 1, info);
	auto* const horseSkills = horse.AddComponent<SkillComponent>(-1);
	horse.AddComponent<PossessableComponent>(5)->LoadDataFromTemplate();
	Game::entityManager->_addEntity(&horse);
	const auto mounted = Capture([&] { possessor->Mount(&horse); });
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(mounted);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_EQ(sets[0].setId, 1);

	GameMessages::AcknowledgePossession ack;
	ack.target = PLAYER;
	ack.possessedObjID = MOUNT + 1;
	GameMessages::NetGameMsgEvent<GameMessages::AcknowledgePossession> event(ack);
	event.sysAddr = ClientAddress();
	event.sender = player.get();
	const auto added = SentGameMessages<GameMessages::AddSkill>(Capture([&] { player->HandleMsg(event); }));
	ASSERT_EQ(added.size(), 2u);
	EXPECT_EQ(added[0].skillID, 1657u);
	EXPECT_EQ(added[0].slotID, BehaviorSlot::Primary);
	EXPECT_EQ(added[1].skillID, 1648u);
	EXPECT_EQ(added[1].slotID, BehaviorSlot::Neck);
	EXPECT_TRUE(horseSkills->IsClientSkill(1657));

	const auto off = Capture([&] { possessor->Dismount(&horse); });
	EXPECT_EQ(SentGameMessages<GameMessages::RemoveSkill>(off).size(), 2u);
	EXPECT_FALSE(horseSkills->IsClientSkill(1657));
	Game::entityManager->_removeEntity(MOUNT + 1);
}

// The dismount skill (1648, a Mount behavior with mount 0) cast by the mount for its rider: the rider gets off it
TEST_F(SkillSetTests, TheDismountSkillDismounts) {
	possessor->Mount(mount.get());
	Acknowledge();
	MountBehavior other(990802);
	other.Load();
	EXPECT_TRUE(other.GetMount());
	MountBehavior dismount(990801);
	dismount.Load();
	EXPECT_FALSE(dismount.GetMount());

	BehaviorContext context(PLAYER);
	context.caster = MOUNT;
	RakNet::BitStream bitStream;
	// mount 1 is in no data: nothing happens
	other.Handle(&context, bitStream, BehaviorBranchContext());
	EXPECT_FALSE(possessor->GetIsDismounting());

	const auto sent = Capture([&] { dismount.Handle(&context, bitStream, BehaviorBranchContext()); });
	EXPECT_TRUE(possessor->GetIsDismounting());
	EXPECT_EQ(mount->GetComponent<PossessableComponent>()->GetPossessor(), LWOOBJID_EMPTY);
	// It reads nothing from the client's stream (the client writes nothing for it)
	EXPECT_EQ(bitStream.GetReadOffset(), 0u);
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_TRUE(sets[0].bRemove);
}

// Cast by the player for what they ride, the same
TEST_F(SkillSetTests, TheDismountSkillFromThePlayer) {
	possessor->Mount(mount.get());
	MountBehavior dismount(990801);
	dismount.Load();
	BehaviorContext context(PLAYER);
	context.caster = PLAYER;
	RakNet::BitStream bitStream;
	dismount.Calculate(&context, bitStream, BehaviorBranchContext());
	EXPECT_TRUE(possessor->GetIsDismounting());
}
