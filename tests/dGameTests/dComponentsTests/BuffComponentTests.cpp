#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BuffComponent.h"
#include "DestroyableComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CombatMessages.h"
#include "Entity.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "PacketTestUtils.h"
#include "EntityManager.h"
#include "TeamManager.h"
#include "TeamsComponent.h"
#include "tinyxml2.h"

class BuffComponentTest : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> target;
	BuffComponent* buffs{};

	void SetUp() override {
		SetUpDependencies();
		if (!CDClientDatabase::isConnected) CDClientDatabase::Connect(":memory:");
		// No rows: buffs without parameters (no effects, no FX)
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS BuffParameters (BuffID INTEGER, ParameterName TEXT, NumberValue REAL, StringValue TEXT, EffectID INTEGER);");
		// Teammates are made through the entity manager
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		target = std::make_unique<Entity>(0x0102030405060708LL, info);
		buffs = target->AddComponent<BuffComponent>(-1);
	}

	void TearDown() override {
		target.reset();
		TearDownDependencies();
	}

	std::vector<GameMessages::AddBuff> AddBuffs(const std::function<void()>& send) {
		return GameMessageTestUtils::SentGameMessages<GameMessages::AddBuff>(PacketTestUtils::Capture(send));
	}

	std::vector<GameMessages::RemoveBuff> RemoveBuffs(const std::function<void()>& send) {
		return GameMessageTestUtils::SentGameMessages<GameMessages::RemoveBuff>(PacketTestUtils::Capture(send));
	}

	// An item's stacking buff as live sent it (buffs 3, 4 and 5): cancel on logout, remove buff and unequip
	void AddItemBuff(const int32_t id, const float duration = 0.0f) {
		buffs->ApplyBuff(id, duration, target->GetObjectID(), false, false, false, true, true, false, true, false, false,
			false, true);
	}
};

// Live sent buff 33's 1.5 s as 1500 ms; whole seconds only would make it 1000
TEST_F(BuffComponentTest, AddBuffKeepsFractionsOfASecond) {
	EXPECT_EQ(BuffComponent::DurationMs(1.5f), 1500u);
	EXPECT_EQ(BuffComponent::DurationMs(60.0f), 60000u);
	EXPECT_EQ(BuffComponent::DurationMs(0.0f), 0u);
	EXPECT_EQ(BuffComponent::DurationMs(-1.0f), 0u);

	const auto sent = AddBuffs([&] { buffs->ApplyBuff(33, 1.5f, LWOOBJID_EMPTY); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].uiDurationMS, 1500u);
}

// Live: a buff's own AddBuff has no addedBy, apply_on_teammates is kept and the construction carries it
TEST_F(BuffComponentTest, OwnBuffHasNoAddedByAndKeepsApplyOnTeammates) {
	constexpr LWOOBJID caster = 0x1000000000000001LL;
	const auto sent = AddBuffs([&] {
		buffs->ApplyBuff(10, 60.0f, caster, false, false, true, false, true, false, false, false, true);
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_FALSE(sent[0].bAddedByTeammate);
	EXPECT_TRUE(sent[0].bApplyOnTeammates);
	EXPECT_EQ(sent[0].i64AddedBy, LWOOBJID_EMPTY);

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs{}; uint32_t count{}, id{}; bool hasTime{}; uint32_t ms{};
	ASSERT_TRUE(construction.Read(hasBuffs) && hasBuffs);
	ASSERT_TRUE(construction.Read(count) && count == 1u);
	ASSERT_TRUE(construction.Read(id) && construction.Read(hasTime) && hasTime && construction.Read(ms));
	EXPECT_EQ(id, 10u);
	bool flags[8]{};
	for (auto& flag : flags) ASSERT_TRUE(construction.Read(flag));
	bool addedByTeammate{}, applyOnTeammates{};
	ASSERT_TRUE(construction.Read(addedByTeammate) && construction.Read(applyOnTeammates));
	EXPECT_FALSE(addedByTeammate);
	EXPECT_TRUE(applyOnTeammates);
}

// A teammate's copy names its source, in the AddBuff and in the construction
TEST_F(BuffComponentTest, TeammateCopyNamesItsSource) {
	constexpr LWOOBJID caster = 0x1000000000000001LL;
	const auto sent = AddBuffs([&] {
		buffs->ApplyBuff(10, 60.0f, caster, false, false, true, false, true, false, false, false, false, true);
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_TRUE(sent[0].bAddedByTeammate);
	EXPECT_FALSE(sent[0].bApplyOnTeammates);
	EXPECT_EQ(sent[0].i64AddedBy, caster);

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs{}; uint32_t count{}, id{}; bool hasTime{}; uint32_t ms{};
	ASSERT_TRUE(construction.Read(hasBuffs) && construction.Read(count) && construction.Read(id));
	ASSERT_TRUE(construction.Read(hasTime) && construction.Read(ms));
	bool flags[8]{};
	for (auto& flag : flags) ASSERT_TRUE(construction.Read(flag));
	bool addedByTeammate{}, applyOnTeammates{};
	LWOOBJID addedBy{};
	ASSERT_TRUE(construction.Read(addedByTeammate) && construction.Read(applyOnTeammates) && construction.Read(addedBy));
	EXPECT_TRUE(addedByTeammate);
	EXPECT_EQ(addedBy, caster);
}

// Live: a team buff goes to each teammate in the world as their copy, named after the caster
TEST_F(BuffComponentTest, TeamBuffGoesToTeammates) {
	auto* const caster = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900310);
	caster->AddComponent<TeamsComponent>(-1);
	auto* const teammate = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900311);
	teammate->AddComponent<TeamsComponent>(-1);
	auto* const casterBuffs = caster->AddComponent<BuffComponent>(-1);
	auto* const teammateBuffs = teammate->AddComponent<BuffComponent>(-1);
	constexpr LWOOBJID teamID = 78;
	TeamManager::Instance()->UpdateTeam(teamID, 0, { caster->GetObjectID(), teammate->GetObjectID(), 288300744895900399 });

	const auto sent = AddBuffs([&] {
		casterBuffs->ApplyBuff(10, 60.0f, caster->GetObjectID(), false, false, true, false, true, false, false, false, true);
	});
	EXPECT_TRUE(teammateBuffs->HasBuff(10));
	TeamManager::Instance()->DeleteTeam(teamID);

	ASSERT_EQ(sent.size(), 2u);
	EXPECT_EQ(sent[0].target, caster->GetObjectID());
	EXPECT_FALSE(sent[0].bAddedByTeammate);
	EXPECT_EQ(sent[1].target, teammate->GetObjectID());
	EXPECT_TRUE(sent[1].bAddedByTeammate);
	EXPECT_FALSE(sent[1].bApplyOnTeammates);
	EXPECT_EQ(sent[1].i64AddedBy, caster->GetObjectID());
}

// Without apply_on_teammates the buff stays on its target
TEST_F(BuffComponentTest, OwnBuffStaysOnItsTarget) {
	auto* const caster = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900312);
	caster->AddComponent<TeamsComponent>(-1);
	auto* const teammate = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900313);
	teammate->AddComponent<TeamsComponent>(-1);
	auto* const casterBuffs = caster->AddComponent<BuffComponent>(-1);
	auto* const teammateBuffs = teammate->AddComponent<BuffComponent>(-1);
	constexpr LWOOBJID teamID = 79;
	TeamManager::Instance()->UpdateTeam(teamID, 0, { caster->GetObjectID(), teammate->GetObjectID() });

	const auto sent = AddBuffs([&] { casterBuffs->ApplyBuff(8, 60.0f, caster->GetObjectID()); });
	TeamManager::Instance()->DeleteTeam(teamID);

	EXPECT_EQ(sent.size(), 1u);
	EXPECT_FALSE(teammateBuffs->HasBuff(8));
}

namespace {
	// A character's save with the given <buff> children
	std::unique_ptr<tinyxml2::XMLDocument> SaveWithBuffs(const char* buffs) {
		auto doc = std::make_unique<tinyxml2::XMLDocument>();
		const std::string xml = std::string("<obj><dest><buff>") + buffs + "</buff></dest></obj>";
		doc->Parse(xml.c_str());
		return doc;
	}
}

// Every attribute of a buff survives a save and a load; buffs that end on a zone change are not saved
TEST_F(BuffComponentTest, SavedBuffsRoundTrip) {
	const auto save = SaveWithBuffs(R"(<b id="3" t="12.5" tk="1.5" tt="2.5" s="4" sr="77" b="9" refCount="2" cancelOnDamaged="1" cancelOnDeath="0" cancelOnLogout="1" cancelOnRemoveBuff="0" cancelOnUi="1" cancelOnUnequip="0" cancelOnZone="0" applyOnTeammates="1"/><b id="5" t="1" tk="0" tt="0" s="0" sr="0" b="0" refCount="1" cancelOnZone="1"/>)");
	buffs->LoadFromSaveData(*save);

	tinyxml2::XMLDocument out;
	ASSERT_EQ(out.Parse("<obj><dest><buff><b id=\"99\"/></buff></dest></obj>"), tinyxml2::XML_SUCCESS);
	buffs->WriteSaveData(out);
	const auto* const buff = out.FirstChildElement("obj")->FirstChildElement("dest")->FirstChildElement("buff");
	const auto* const entry = buff->FirstChildElement("b");
	ASSERT_NE(entry, nullptr);
	EXPECT_EQ(entry->NextSiblingElement("b"), nullptr) << "the old entries are replaced and the zone-bound buff is not saved";
	EXPECT_EQ(entry->IntAttribute("id"), 3);
	EXPECT_EQ(entry->FloatAttribute("t"), 12.5f);
	EXPECT_EQ(entry->FloatAttribute("tk"), 1.5f);
	EXPECT_EQ(entry->FloatAttribute("tt"), 2.5f);
	EXPECT_EQ(entry->IntAttribute("s"), 4);
	EXPECT_EQ(entry->Int64Attribute("sr"), 77);
	EXPECT_EQ(entry->IntAttribute("b"), 9);
	EXPECT_EQ(entry->IntAttribute("refCount"), 2);
	EXPECT_TRUE(entry->BoolAttribute("cancelOnDamaged"));
	EXPECT_FALSE(entry->BoolAttribute("cancelOnDeath"));
	EXPECT_TRUE(entry->BoolAttribute("cancelOnLogout"));
	EXPECT_FALSE(entry->BoolAttribute("cancelOnRemoveBuff"));
	EXPECT_TRUE(entry->BoolAttribute("cancelOnUi"));
	EXPECT_FALSE(entry->BoolAttribute("cancelOnUnequip"));
	EXPECT_FALSE(entry->BoolAttribute("cancelOnZone"));
	EXPECT_TRUE(entry->BoolAttribute("applyOnTeammates"));
}

// A save with no <buff> element (an old character) loads nothing and the next save gains an empty one
TEST_F(BuffComponentTest, OldSaveWithoutBuffElementLoadsNone) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse("<obj><dest hc=\"5\"/></obj>"), tinyxml2::XML_SUCCESS);
	buffs->LoadFromSaveData(doc);
	EXPECT_FALSE(buffs->HasBuff(3));
	buffs->WriteSaveData(doc);
	EXPECT_NE(doc.FirstChildElement("obj")->FirstChildElement("dest")->FirstChildElement("buff"), nullptr);
	EXPECT_EQ(doc.FirstChildElement("obj")->FirstChildElement("dest")->FirstChildElement("buff")->FirstChildElement("b"), nullptr);
}

// An equipped item adds its buff again on every load: with the saved buff that must not count 2
TEST_F(BuffComponentTest, ItemAddingASavedBuffAgainWhileLoadingCountsOnce) {
	const auto save = SaveWithBuffs(R"(<b id="3" t="0" tk="0" tt="0" s="0" sr="0" b="0" refCount="1" cancelOnDamaged="0" cancelOnDeath="0" cancelOnLogout="1" cancelOnRemoveBuff="1" cancelOnUi="0" cancelOnUnequip="1" cancelOnZone="0" applyOnTeammates="0"/>)");
	buffs->LoadFromSaveData(*save);
	ASSERT_EQ(buffs->GetRefCount(3), 1);

	buffs->ApplyBuff(3, 0.0f, target->GetObjectID(), false, false, false, true, true, false, true);
	buffs->SettleSavedBuffs();
	EXPECT_EQ(buffs->GetRefCount(3), 1);

	buffs->RemoveBuff(3, true);
	EXPECT_FALSE(buffs->HasBuff(3));
}

// A count the save got wrong (or none, from before counts were saved) is replaced by the item's add
TEST_F(BuffComponentTest, SavedCountIsReplacedWhileLoading) {
	const auto save = SaveWithBuffs(R"(<b id="3" t="0" tk="0" tt="0" s="0" sr="0" b="0" refCount="5" cancelOnUnequip="1" cancelOnRemoveBuff="1"/><b id="4" t="0" tk="0" s="0" sr="0" b="0"/>)");
	buffs->LoadFromSaveData(*save);
	EXPECT_EQ(buffs->GetRefCount(3), 5);
	EXPECT_EQ(buffs->GetRefCount(4), 0);
	EXPECT_TRUE(buffs->HasBuff(4));

	buffs->ApplyBuff(3, 0.0f, target->GetObjectID(), false, false, false, true, true, false, true);
	buffs->ApplyBuff(4, 0.0f, target->GetObjectID(), false, false, false, true, true, false, true);
	buffs->SettleSavedBuffs();
	EXPECT_EQ(buffs->GetRefCount(3), 1);
	EXPECT_EQ(buffs->GetRefCount(4), 1);
}

// A saved buff nothing adds again while loading stays as saved
TEST_F(BuffComponentTest, SavedBuffNothingAddsStays) {
	const auto save = SaveWithBuffs(R"(<b id="55" t="0" tk="0" tt="0" s="0" sr="0" b="0" refCount="1" cancelOnRemoveBuff="1"/>)");
	buffs->LoadFromSaveData(*save);
	buffs->SettleSavedBuffs();
	EXPECT_EQ(buffs->GetRefCount(55), 1);

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs{}; uint32_t count{}, id{};
	ASSERT_TRUE(construction.Read(hasBuffs) && hasBuffs && construction.Read(count) && construction.Read(id));
	EXPECT_EQ(count, 1u);
	EXPECT_EQ(id, 55u);
}

// Loading unequips and equips the items again: a buff counted down to nothing and added again in the same frame
// is a new buff, not one the end of the frame takes away
TEST_F(BuffComponentTest, BuffRemovedAndAddedInOneFrameStays) {
	buffs->ApplyBuff(3, 0.0f, target->GetObjectID(), false, false, false, true, true, false, true);
	buffs->RemoveBuff(3, true);
	EXPECT_FALSE(buffs->HasBuff(3));

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs = true;
	ASSERT_TRUE(construction.Read(hasBuffs));
	EXPECT_FALSE(hasBuffs);

	const auto sent = AddBuffs([&] { buffs->ApplyBuff(3, 0.0f, target->GetObjectID(), false, false, false, true, true, false, true); });
	EXPECT_EQ(sent.size(), 1u);
	buffs->Run(0.016f);
	EXPECT_TRUE(buffs->HasBuff(3));
	EXPECT_EQ(buffs->GetRefCount(3), 1);
}

// Two items with the same stacking buff: unequipping one keeps it, on the server as on the client
TEST_F(BuffComponentTest, StackingBuffCountsEachItem) {
	const auto added = AddBuffs([&] { AddItemBuff(3); AddItemBuff(3); });
	ASSERT_EQ(added.size(), 2u);
	EXPECT_TRUE(added[0].bUseRefCount);
	EXPECT_TRUE(added[1].bUseRefCount);
	EXPECT_EQ(buffs->GetRefCount(3), 2);

	auto removed = RemoveBuffs([&] { buffs->RemoveBuff(3, true); });
	ASSERT_EQ(removed.size(), 1u);
	EXPECT_TRUE(removed[0].bFromUnEquip);
	EXPECT_TRUE(buffs->HasBuff(3));
	EXPECT_EQ(buffs->GetRefCount(3), 1);

	removed = RemoveBuffs([&] { buffs->RemoveBuff(3, true); });
	EXPECT_EQ(removed.size(), 1u);
	EXPECT_FALSE(buffs->HasBuff(3));
}

// Without use_ref_count adding it again sends an AddBuff but counts 1, so one removal takes it
TEST_F(BuffComponentTest, BuffWithoutRefCountDoesNotStack) {
	const auto added = AddBuffs([&] {
		buffs->ApplyBuff(32, 0.0f, target->GetObjectID());
		buffs->ApplyBuff(32, 0.0f, target->GetObjectID());
	});
	ASSERT_EQ(added.size(), 2u);
	EXPECT_FALSE(added[1].bUseRefCount);
	EXPECT_EQ(buffs->GetRefCount(32), 1);

	buffs->RemoveBuff(32);
	EXPECT_FALSE(buffs->HasBuff(32));
}

// Adding it again starts the timer over with the duration it was first added with
TEST_F(BuffComponentTest, AddingAgainRestartsTheFirstDuration) {
	buffs->ApplyBuff(33, 10.0f, target->GetObjectID());
	buffs->Run(6.0f);
	buffs->ApplyBuff(33, 20.0f, target->GetObjectID());
	buffs->Run(9.0f);
	EXPECT_TRUE(buffs->HasBuff(33));
	buffs->Run(2.0f);
	EXPECT_FALSE(buffs->HasBuff(33));
}

// A buff runs out whatever its count
TEST_F(BuffComponentTest, StackedBuffRunsOut) {
	AddItemBuff(3, 1.0f);
	AddItemBuff(3, 1.0f);
	buffs->Run(1.5f);
	buffs->Run(0.0f);
	EXPECT_FALSE(buffs->HasBuff(3));
}

// A RemoveBuff behavior only counts down a buff added with cancel_on_remove_buff
TEST_F(BuffComponentTest, RemoveBehaviorOnlyCountsDownCancelOnRemoveBuff) {
	buffs->ApplyBuff(7, 0.0f, target->GetObjectID(), false, false, true, false, false);
	const auto removed = RemoveBuffs([&] { buffs->RemoveBuff(7, false, false, false, true); });
	EXPECT_TRUE(removed.empty());
	EXPECT_TRUE(buffs->HasBuff(7));

	buffs->RemoveBuff(7);
	EXPECT_FALSE(buffs->HasBuff(7));
}

// The construction has no use_ref_count, so after loading a buff the client got in it does not stack
TEST_F(BuffComponentTest, BuffInTheConstructionDoesNotStack) {
	AddItemBuff(3);
	buffs->SettleSavedBuffs();
	AddItemBuff(3);
	EXPECT_EQ(buffs->GetRefCount(3), 1);
}

// As the client: a dead object takes no new buff, but a teammate's copy of a team buff still goes on
TEST_F(BuffComponentTest, DeadObjectOnlyTakesATeammatesCopy) {
	auto* const destroyable = target->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(4);
	destroyable->SetHealth(4);
	destroyable->SetIsDead(true);

	const auto ignored = AddBuffs([&] { buffs->ApplyBuff(33, 10.0f, target->GetObjectID()); });
	EXPECT_TRUE(ignored.empty());
	EXPECT_FALSE(buffs->HasBuff(33));

	constexpr LWOOBJID teammate = 0x1000000000000002LL;
	const auto copy = AddBuffs([&] {
		buffs->ApplyBuff(10, 60.0f, teammate, false, false, true, false, true, false, false, false, false, true);
	});
	EXPECT_EQ(copy.size(), 1u);
	EXPECT_TRUE(buffs->HasBuff(10));

	destroyable->SetIsDead(false);
	buffs->ApplyBuff(33, 10.0f, target->GetObjectID());
	EXPECT_TRUE(buffs->HasBuff(33));
}

// Leaving a team takes the player's copies of teammates' team buffs (nothing is sent: the client does it itself);
// their own team buff and the teammates' copies stay while the team lasts
TEST_F(BuffComponentTest, LeavingATeamTakesTheTeamBuffCopies) {
	auto* const caster = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900320);
	caster->AddComponent<TeamsComponent>(-1);
	auto* const leaver = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900321);
	leaver->AddComponent<TeamsComponent>(-1);
	auto* const stayer = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900322);
	stayer->AddComponent<TeamsComponent>(-1);
	auto* const casterBuffs = caster->AddComponent<BuffComponent>(-1);
	auto* const leaverBuffs = leaver->AddComponent<BuffComponent>(-1);
	auto* const stayerBuffs = stayer->AddComponent<BuffComponent>(-1);
	constexpr LWOOBJID teamID = 80;
	TeamManager::Instance()->UpdateTeam(teamID, 0, { caster->GetObjectID(), leaver->GetObjectID(), stayer->GetObjectID() });
	casterBuffs->ApplyBuff(10, 60.0f, caster->GetObjectID(), false, false, true, false, true, false, false, false, true);
	ASSERT_TRUE(leaverBuffs->HasBuff(10));

	const auto removed = RemoveBuffs([&] {
		TeamManager::Instance()->UpdateTeam(teamID, 0, { caster->GetObjectID(), stayer->GetObjectID() });
	});
	EXPECT_TRUE(removed.empty());
	EXPECT_FALSE(leaverBuffs->HasBuff(10));
	EXPECT_TRUE(stayerBuffs->HasBuff(10));
	EXPECT_TRUE(casterBuffs->HasBuff(10));

	// Down to one: the team is gone for everyone
	TeamManager::Instance()->UpdateTeam(teamID, 0, { caster->GetObjectID() });
	EXPECT_FALSE(stayerBuffs->HasBuff(10));
	EXPECT_TRUE(casterBuffs->HasBuff(10));
	TeamManager::Instance()->DeleteTeam(teamID);
}

// A character saved with 0 health and 0 armor is not in the death state while it loads: its items' buffs go on
TEST_F(BuffComponentTest, CharacterLoadedWithNoHealthTakesItsItemBuffs) {
	auto* const destroyable = target->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(4);
	destroyable->SetHealth(0);
	destroyable->SetArmor(0);
	ASSERT_FALSE(destroyable->GetIsDead());

	const auto save = SaveWithBuffs(R"(<b id="3" t="0" tk="0" tt="0" s="0" sr="0" b="0" refCount="1" cancelOnLogout="1" cancelOnRemoveBuff="1" cancelOnUnequip="1"/>)");
	buffs->LoadFromSaveData(*save);
	buffs->RemoveBuff(3, true);
	const auto sent = AddBuffs([&] { AddItemBuff(3); AddItemBuff(4); });
	buffs->SettleSavedBuffs();
	EXPECT_EQ(sent.size(), 2u);
	EXPECT_EQ(buffs->GetRefCount(3), 1);
	EXPECT_EQ(buffs->GetRefCount(4), 1);
}
