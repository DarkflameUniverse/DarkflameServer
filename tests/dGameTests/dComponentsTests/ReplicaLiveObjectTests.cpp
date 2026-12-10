// Updates of object blocks (model, pet, scripted activity, bouncer) against live serializations from the 2014 captures:
// for the same state, what the component writes must be the live bits. Each live sample names its capture and packet.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "GameMessages.h"
#include "BaseCombatAIComponent.h"
#include "BouncerComponent.h"
#include "DestroyableComponent.h"
#include "ItemComponent.h"
#include "RenderComponent.h"
#include "SimplePhysicsComponent.h"
#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "LUPExhibitComponent.h"
#include "ModelComponent.h"
#include "PetComponent.h"
#include "PossessableComponent.h"
#include "ReplicaLiveBits.h"
#include "ScriptedActivityComponent.h"
#include "SoundTriggerComponent.h"

using namespace ReplicaLiveBits;

class ReplicaLiveObjectTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	void ConnectRegistry() {
		if (CDClientDatabase::isConnected) return;
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	}

	static void SetPetOwner(PetComponent& pet, const LWOOBJID owner) { pet.m_Owner = owner; }
};

// Live (FTP, Avant Gardens 2, idx 4804; LOT 16248 on a property): the model paused. The model block (not pickable,
// type 2, where it was placed) and the behaviors (none, paused); updates leave the editing info out.
TEST_F(ReplicaLiveObjectTest, PropertyModelPausedIsLive) {
	info.lot = 16248;
	CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	info.pos = NiPoint3(-29.600000381469727f, 432.9599914550781f, -45.60000228881836f);
	info.rot = NiQuaternion(0.7071067690849304f, 0.0f, -0.7071067690849304f, 0.0f);
	info.settings.Insert<bool>(u"propertyObjectID", true);
	Entity model(288300744895895840, info);
	auto* const component = model.AddComponent<ModelComponent>(-1);
	component->Pause();
	EXPECT_EQ(Serialized(*component), FromHex("8080000033733b30785eb610d9d98db0bcc10d4fc00000003cc10d6fc0000000200000001", 292));
}

// The same update as the whole live packet (network ID 4936): simple physics, item and render with nothing to send,
// the model's blocks, and the model's destroyable after all of them with nothing to send.
TEST_F(ReplicaLiveObjectTest, PropertyModelPausedIsTheLivePacket) {
	info.lot = 16248;
	CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	info.pos = NiPoint3(-29.600000381469727f, 432.9599914550781f, -45.60000228881836f);
	info.rot = NiQuaternion(0.7071067690849304f, 0.0f, -0.7071067690849304f, 0.0f);
	info.settings.Insert<bool>(u"propertyObjectID", true);
	Entity model(288300744895895840, info);
	model.AddComponent<SimplePhysicsComponent>(-1);
	model.AddComponent<ItemComponent>(-1);
	auto* const component = model.AddComponent<ModelComponent>(-1);
	model.AddComponent<RenderComponent>(-1);
	model.AddComponent<DestroyableComponent>(-1);
	// What the construction left to send
	SerializationHex(model, 4936);
	component->Pause();
	EXPECT_EQ(SerializationHex(model, 4936), "27481304040000019b99d983c2f5b086cecc6d85e6086a7e00000001e6086b7e000000010000000080");
}

// Live (GruntMonkey, talk to Echs Ray, idx 10662; LOT 3261, a wild pet): status 2, no ability, no interaction, no
// owner, no names.
TEST_F(ReplicaLiveObjectTest, WildPetStatusIsLive) {
	info.lot = 3261;
	Entity pet(288300744895900200, info);
	auto* const component = pet.AddComponent<PetComponent>(-1);
	component->SetStatus(2);
	EXPECT_EQ(Serialized(*component), FromHex("81000000000000000", 68));
	// Live, idx 10666: the same pet's next update, nothing of the pet block changed: its flag 0
	EXPECT_EQ(Serialized(*component), "0");
}

// Live (GruntMonkey, Forbidden Valley hidden treasure, idx 4450; LOT 5641): a tamed pet's construction left the combat
// AI block out (flag 0), as 55 of 69 live tamed pet constructions did; wild pets always had it (state idle, no target).
TEST_F(ReplicaLiveObjectTest, TamedPetConstructionHasNoCombatAi) {
	ConnectRegistry();
	for (const auto* const table : {
		"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
		"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
		"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
		}) {
		CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
	}
	info.lot = 5641;
	Entity pet(1152921510436607100, info);
	auto* const petComponent = pet.AddComponent<PetComponent>(-1);
	auto* const ai = pet.AddComponent<BaseCombatAIComponent>(-1);
	ai->SetState(AiState::idle); // a wild pet that finished spawning
	EXPECT_EQ(Serialized(*ai, true), FromHex("8000000000000000000000000", 97));
	SetPetOwner(*petComponent, 1152921510436607007);
	EXPECT_EQ(Serialized(*ai, true), "0");
}

// Live (same capture, idx 28177; LOT 9732): a player's first activity value (1) in a scripted activity.
TEST_F(ReplicaLiveObjectTest, ScriptedActivityPlayerValueIsLive) {
	ConnectRegistry();
	info.lot = 9732;
	Entity activity(288300744895900300, info);
	auto* const component = activity.AddComponent<ScriptedActivityComponent>(-1);
	Serialized(*component);
	component->SetActivityValue(1152921508091067022, 0, 1.0f);
	EXPECT_EQ(Serialized(*component), FromHex("80800000477d5667800000080000401f8000000000000000000000000000000000000000000000000000000000000000000000000", 417));
	EXPECT_EQ(Serialized(*component), "0");
}

// Live (GruntMonkey, first time starting, idx 255 and 13225 of talk to Echs Ray; LOTs 6316 and 7804): a bouncer writes
// its pet flags with every update, the bouncer flag only while a pet can use it.
TEST_F(ReplicaLiveObjectTest, BouncerFlagsAreLive) {
	info.lot = 6316;
	Entity bouncer(288300744895911313, info);
	auto* const component = bouncer.AddComponent<BouncerComponent>(-1);
	EXPECT_EQ(Serialized(*component), FromHex("0", 1));
	component->SetPetEnabled(true);
	component->SetPetBouncerEnabled(true);
	EXPECT_EQ(Serialized(*component), FromHex("c", 2));
	EXPECT_EQ(Serialized(*component), FromHex("c", 2));
}

// Live (GruntMonkey, Velocity Lane orbs, idx 1903; LOT 8092, a race car): the player gets in. The possessor, no
// animation flag, not depossessing immediately.
TEST_F(ReplicaLiveObjectTest, PossessableDriverIsLive) {
	ConnectRegistry();
	CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	info.lot = 8092;
	Entity car(288300744895900400, info);
	auto* const component = car.AddComponent<PossessableComponent>(-1);
	Serialized(*component);
	component->SetPossessor(1152921510423021536);
	EXPECT_EQ(Serialized(*component), FromHex("f831ead6804000040", 68));
	EXPECT_EQ(Serialized(*component), "0");
}

// Live (GruntMonkey, Starbase 3001 via the Jadeoria rocket, idx 555; LOT 9461): the exhibit turned from 11423 to 11979.
TEST_F(ReplicaLiveObjectTest, LupExhibitChangeIsLive) {
	info.lot = 9461;
	Entity exhibit(288300744895900500, info);
	auto* const component = exhibit.AddComponent<LUPExhibitComponent>(-1);
	component->NextLUPExhibit();
	component->NextLUPExhibit();
	Serialized(*component);
	component->NextLUPExhibit();
	EXPECT_EQ(Serialized(*component), FromHex("e59700000", 33));
	EXPECT_EQ(Serialized(*component), "0");
}

// Live (GruntMonkey, Pet Cove treasure hunter, idx 21583; LOT 9741, the concert stage): the construction's mixer
// program, "Concert" with result 1 (as in every live sound trigger); the block's last 104 bits
TEST_F(ReplicaLiveObjectTest, SoundTriggerMixerProgramIsLive) {
	info.lot = 9741;
	Entity stage(288300744895889447, info);
	stage.SetVar<std::string>(u"NDAudioMixerProgram_Name", "Concert");
	auto* const sound = stage.AddComponent<SoundTriggerComponent>(-1); // reads the config
	const auto written = Serialized(*sound, true);
	const auto live = FromHex("810921b7b731b2b93a2fa13932b0b5afa132b0ba008000000000405f8721b7b731b2b93a2fa3bab4ba30b9008000000000405f800000c104c12ab7854724cdade26abb12a4cd808000000083a1b7b731b2b93a008000000", 697);
	ASSERT_GE(written.size(), 104u);
	EXPECT_EQ(written.substr(written.size() - 104), live.substr(live.size() - 104));
}
