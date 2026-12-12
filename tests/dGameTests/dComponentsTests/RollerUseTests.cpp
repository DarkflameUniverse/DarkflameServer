// A projectile launcher (roller) in use, as the Castle Defense catapult (LOT 16641: roller 1, possessable 14): using
// it seats the player in it, gives them its skill load out's skill set for the level its script picks and tells
// their client (UseLauncher, SetActiveProjectileSkill, StartLauncher); the user's aim goes to everyone in its
// updates; leaving, or getting off it any other way, ends the use for everyone (ActivityExit) and takes the set away.
#include "GameDependencies.h"

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDSkillSetsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "RollerComponent.h"
#include "SkillComponent.h"
#include "SkillMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	std::string Bits(const RakNet::BitStream& stream) {
		std::string bits;
		for (uint32_t i = 0; i < stream.GetNumberOfBitsUsed(); ++i) bits += (stream.GetData()[i / 8] & (0x80 >> (i % 8))) ? '1' : '0';
		return bits;
	}
}

class RollerUseTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x100000000000000ELL;
	static constexpr LWOOBJID OTHER = 0x100000000000000FLL;
	static constexpr LWOOBJID CATAPULT = 0x1000000000000060LL;
	static constexpr LOT CATAPULT_LOT = 16641;

	struct Player {
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
		PossessorComponent* possessor{};
		SkillComponent* skills{};
	};

	Player player;
	Player other;
	std::unique_ptr<Entity> catapult;
	RollerComponent* roller{};
	SkillComponent* catapultSkills{};
	int32_t loadLevel = 1;

	void MakePlayer(Player& made, const LWOOBJID id, const uint32_t port) {
		info.lot = 1;
		made.character = std::make_unique<Character>(static_cast<uint32_t>(id & 0xFF), nullptr);
		made.entity = std::make_unique<Entity>(id, info);
		made.entity->SetCharacter(made.character.get());
		made.character->SetEntity(made.entity.get());
		auto address = ClientAddress();
		address.port = port;
		made.entity->AddComponent<CharacterComponent>(-1, made.character.get(), address);
		made.skills = made.entity->AddComponent<SkillComponent>(-1);
		made.possessor = made.entity->AddComponent<PossessorComponent>(-1);
		Game::entityManager->_addEntity(made.entity.get());
	}

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER)",
			"SkillSets (id INTEGER, slot1 INTEGER, slot2 INTEGER, slot3 INTEGER, slot4 INTEGER, priority REAL, description TEXT)",
			"ProjectileLauncherComponent (id INTEGER, skillLoadOutID INTEGER, description TEXT)",
			"SkillLoadOut (id INTEGER, loadLevel1 INTEGER, loadLevel2 INTEGER, loadLevel3 INTEGER, loadLevel4 INTEGER, loadLevel5 INTEGER, description TEXT)",
			"SkillLoadLevels (id INTEGER, skillSetID INTEGER, reticleSlot1 INTEGER, reticleSlot2 INTEGER, reticleSlot3 INTEGER, reticleSlot4 INTEGER, description TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		// The client's catapult rows
		CDClientDatabase::ExecuteDML("INSERT INTO PossessableComponent VALUES (14, 1, 1, NULL);");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillSets VALUES (5, 1655, NULL, NULL, NULL, 100.0, ''), (11, 1653, NULL, NULL, NULL, 100.0, '');");
		CDClientDatabase::ExecuteDML("INSERT INTO ProjectileLauncherComponent VALUES (1, 1, 'test');");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillLoadOut VALUES (1, 1, 4, NULL, NULL, NULL, 'PROTO Catapult');");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillLoadLevels VALUES (1, 5, 10103, NULL, NULL, NULL, ''), (4, 11, 10103, NULL, NULL, NULL, '');");
		CDSkillSetsTable::Instance().LoadValuesFromDatabase();
		CDProjectileLauncherComponentTable::Instance().LoadValuesFromDatabase();
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(1), 0);
		registry.insert_or_assign(static_cast<uint64_t>(CATAPULT_LOT), 0);

		MakePlayer(player, PLAYER, 2003);
		MakePlayer(other, OTHER, 2004);
		info.lot = CATAPULT_LOT;
		catapult = std::make_unique<Entity>(CATAPULT, info);
		catapultSkills = catapult->AddComponent<SkillComponent>(-1);
		roller = catapult->AddComponent<RollerComponent>(1);
		catapult->AddComponent<PossessableComponent>(14)->LoadDataFromTemplate();
		// The script's load level
		catapult->RegisterMsg(MessageType::Game::GET_ACTIVE_SKILL_LOAD_LEVEL, [this](GameMessages::GameMsg& msg) {
			static_cast<GameMessages::GetActiveSkillLoadLevel&>(msg).iLoadLevel = loadLevel;
			return true;
		}, MsgOrder::Script);
		Game::entityManager->_addEntity(catapult.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(CATAPULT);
		catapult.reset();
		for (auto* const made : { &player, &other }) {
			Game::entityManager->_removeEntity(made->entity->GetObjectID());
			made->entity->SetCharacter(nullptr);
			made->entity.reset();
			made->character.reset();
		}
		CDClientDatabase::Disconnect();
		TearDownDependencies();
	}

	std::vector<CapturedPacket> Use(Player& user) {
		return Capture([&] { catapult->OnUse(user.entity.get()); });
	}

	template<typename Msg>
	std::vector<CapturedPacket> FromClient(Entity& to, Msg msg, Entity* const sender) {
		msg.target = to.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return Capture([&] { to.HandleMsg(event); });
	}

	std::vector<CapturedPacket> Acknowledge(Player& user) {
		GameMessages::AcknowledgePossession ack;
		ack.possessedObjID = CATAPULT;
		return FromClient(*user.entity, ack, user.entity.get());
	}

	std::vector<CapturedPacket> Exit(Player& from, const LWOOBJID userID) {
		GameMessages::RequestActivityExit exit;
		exit.userID = userID;
		exit.bUserCancel = true;
		return FromClient(*catapult, exit, from.entity.get());
	}
};

TEST_F(RollerUseTests, UsingSeatsThePlayerWithTheNormalShot) {
	const auto sent = Use(player);
	EXPECT_EQ(roller->GetUserID(), PLAYER);
	EXPECT_EQ(player.possessor->GetPossessable(), CATAPULT);
	EXPECT_EQ(catapult->GetComponent<PossessableComponent>()->GetPossessor(), PLAYER);
	EXPECT_EQ(roller->GetSkillSetID(), 5);
	EXPECT_EQ(roller->GetProjectileSkill(), 1655u);

	// The skill set to the player
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_EQ(sets[0].target, PLAYER);
	EXPECT_EQ(sets[0].setId, 5);
	EXPECT_EQ(sets[0].possessedId, CATAPULT);

	// The launcher's messages to the user's client only, in order
	std::vector<MessageType::Game> launcher;
	for (const auto& packet : sent) {
		const auto ids = SentGameMessageIds({ packet });
		if (ids.empty()) continue;
		const auto id = ids[0];
		if (id == MessageType::Game::USE_LAUNCHER || id == MessageType::Game::SET_ACTIVE_PROJECTILE_SKILL || id == MessageType::Game::START_LAUNCHER) {
			launcher.push_back(id);
			EXPECT_FALSE(packet.broadcast);
			EXPECT_EQ(packet.sysAddr, ClientAddress());
		}
	}
	EXPECT_EQ(launcher, (std::vector<MessageType::Game>{ MessageType::Game::USE_LAUNCHER, MessageType::Game::SET_ACTIVE_PROJECTILE_SKILL, MessageType::Game::START_LAUNCHER }));
	const auto uses = SentGameMessages<GameMessages::UseLauncher>(sent);
	ASSERT_EQ(uses.size(), 1u);
	EXPECT_EQ(uses[0].target, CATAPULT);
	EXPECT_EQ(uses[0].userID, PLAYER);
	const auto skills = SentGameMessages<GameMessages::SetActiveProjectileSkill>(sent);
	ASSERT_EQ(skills.size(), 1u);
	EXPECT_EQ(skills[0].target, CATAPULT);
	EXPECT_EQ(skills[0].skillID, 1655);

	// Once the client has the possession, the catapult gets the shot for the action bar and the server takes it
	EXPECT_FALSE(catapultSkills->IsClientSkill(1655));
	const auto added = SentGameMessages<GameMessages::AddSkill>(Acknowledge(player));
	ASSERT_EQ(added.size(), 1u);
	EXPECT_EQ(added[0].target, CATAPULT);
	EXPECT_EQ(added[0].skillID, 1655u);
	EXPECT_EQ(added[0].slotID, BehaviorSlot::Primary);
	EXPECT_TRUE(catapultSkills->IsClientSkill(1655));
	EXPECT_FALSE(catapultSkills->IsClientSkill(1653));
}

TEST_F(RollerUseTests, TheScriptsSecondLevelIsTheSuperShot) {
	loadLevel = 2;
	const auto sent = Use(player);
	EXPECT_EQ(roller->GetSkillSetID(), 11);
	EXPECT_EQ(roller->GetProjectileSkill(), 1653u);
	const auto skills = SentGameMessages<GameMessages::SetActiveProjectileSkill>(sent);
	ASSERT_EQ(skills.size(), 1u);
	EXPECT_EQ(skills[0].skillID, 1653);
	Acknowledge(player);
	EXPECT_TRUE(catapultSkills->IsClientSkill(1653));
	EXPECT_FALSE(catapultSkills->IsClientSkill(1655));
}

// A level without a skill set (3 here) leaves the projectile skill as it is and gives no set
TEST_F(RollerUseTests, ALevelWithoutASet) {
	loadLevel = 3;
	const auto sent = Use(player);
	EXPECT_EQ(roller->GetUserID(), PLAYER);
	EXPECT_EQ(roller->GetSkillSetID(), 0);
	EXPECT_EQ(roller->GetProjectileSkill(), RollerComponent::DEFAULT_PROJECTILE_SKILL);
	EXPECT_TRUE(SentGameMessages<GameMessages::UseSkillSet>(sent).empty());
	EXPECT_EQ(SentGameMessages<GameMessages::UseLauncher>(sent).size(), 1u);
}

TEST_F(RollerUseTests, OnlyOnePlayerAtATime) {
	Use(player);
	const auto sent = Use(other);
	EXPECT_TRUE(sent.empty());
	EXPECT_EQ(roller->GetUserID(), PLAYER);
	EXPECT_EQ(other.possessor->GetPossessable(), LWOOBJID_EMPTY);
	// The user using it again changes nothing either
	EXPECT_TRUE(Use(player).empty());
}

// A player already possessing something can't sit in it
TEST_F(RollerUseTests, APlayerOnAMountCantUseIt) {
	player.possessor->SetPossessable(0x1000000000000099LL);
	EXPECT_TRUE(Use(player).empty());
	EXPECT_EQ(roller->GetUserID(), LWOOBJID_EMPTY);
}

TEST_F(RollerUseTests, TheUserLeaves) {
	Use(player);
	Acknowledge(player);
	// Another player can't make them leave, nor can the user name someone else
	EXPECT_TRUE(Exit(other, PLAYER).empty());
	EXPECT_TRUE(Exit(player, OTHER).empty());
	EXPECT_EQ(roller->GetUserID(), PLAYER);

	const auto sent = Exit(player, PLAYER);
	EXPECT_EQ(roller->GetUserID(), LWOOBJID_EMPTY);
	EXPECT_EQ(roller->GetSkillSetID(), 0);
	// Every client's launcher lets go
	const auto exits = SentGameMessages<GameMessages::ActivityExit>(sent);
	ASSERT_EQ(exits.size(), 1u);
	EXPECT_EQ(exits[0].target, CATAPULT);
	// The set goes: the catapult's shot, then the set itself
	const auto removed = SentGameMessages<GameMessages::RemoveSkill>(sent);
	ASSERT_EQ(removed.size(), 1u);
	EXPECT_EQ(removed[0].skillID, 1655u);
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_TRUE(sets[0].bRemove);
	EXPECT_EQ(sets[0].setId, 5);
	EXPECT_FALSE(catapultSkills->IsClientSkill(1655));
	// The player gets off it
	EXPECT_TRUE(player.possessor->GetIsDismounting());
	EXPECT_EQ(catapult->GetComponent<PossessableComponent>()->GetPossessor(), LWOOBJID_EMPTY);

	// Once off it, the next player can use it
	player.possessor->OnDismountComplete(CATAPULT);
	Use(other);
	EXPECT_EQ(roller->GetUserID(), OTHER);
}

// Getting off another way (the server dismounting the player, as on death) ends the use too
TEST_F(RollerUseTests, GettingOffEndsTheUse) {
	Use(player);
	Acknowledge(player);
	const auto sent = Capture([&] { player.possessor->Dismount(catapult.get(), true); });
	EXPECT_EQ(roller->GetUserID(), LWOOBJID_EMPTY);
	EXPECT_EQ(SentGameMessages<GameMessages::ActivityExit>(sent).size(), 1u);
	const auto sets = SentGameMessages<GameMessages::UseSkillSet>(sent);
	ASSERT_EQ(sets.size(), 1u);
	EXPECT_TRUE(sets[0].bRemove);
	EXPECT_EQ(sets[0].setId, 5);
	EXPECT_EQ(SentGameMessages<GameMessages::RemoveSkill>(sent).size(), 1u);
}

TEST_F(RollerUseTests, TheUsersAimGoesToEveryone) {
	Use(player);
	GameMessages::UpdateProjectileLauncherRotation rotation;
	rotation.angle = 0.25f;
	rotation.facing = NiPoint3(0.0f, 0.0f, 1.0f);
	rotation.muzzlePos = NiPoint3(1.0f, 2.0f, 3.0f);
	// Not from another player
	FromClient(*catapult, rotation, other.entity.get());
	EXPECT_EQ(roller->GetAngleToFire(), 0.0f);
	FromClient(*catapult, rotation, player.entity.get());
	EXPECT_EQ(roller->GetAngleToFire(), 0.25f);
	EXPECT_EQ(roller->GetFacing(), rotation.facing);
	EXPECT_EQ(roller->GetMuzzlePosition(), rotation.muzzlePos);
}

// The launcher's settings from the script: kept, and sent in the use block
TEST_F(RollerUseTests, TheScriptsSettings) {
	GameMessages::SetProjectileLauncherParams params;
	params.target = CATAPULT;
	params.playerPosOffset = NiPoint3(0.0f, 0.0f, -12.0f);
	params.cameraFOV = 78.0f;
	params.cooldown = 500.0f;
	catapult->HandleMsg(params);
	EXPECT_EQ(roller->GetCameraFOV(), 78.0f);
	EXPECT_EQ(roller->GetCooldown(), 500.0f);
	EXPECT_EQ(roller->GetPlayerPosOffset(), NiPoint3(0.0f, 0.0f, -12.0f));
}

// The replica: the use block is in a construction while someone uses it, and in an update when it changed
TEST_F(RollerUseTests, TheReplicaBytes) {
	GameMessages::SetProjectileLauncherParams params;
	params.target = CATAPULT;
	params.cameraFOV = 78.0f;
	params.cooldown = 1000.0f;
	catapult->HandleMsg(params);

	// Nobody in it: no block, construction or update
	RakNet::BitStream idle;
	roller->Serialize(idle, false);
	EXPECT_EQ(Bits(idle), "0");

	Use(player);
	GameMessages::UpdateProjectileLauncherRotation rotation;
	rotation.angle = 0.5f;
	rotation.facing = NiPoint3(0.0f, 0.0f, 1.0f);
	rotation.muzzlePos = NiPoint3(1.0f, 2.0f, 3.0f);
	FromClient(*catapult, rotation, player.entity.get());

	const auto useBlock = [&](RakNet::BitStream& expected) {
		expected.Write1();
		expected.Write<double>(0.0); // velocity
		expected.Write<double>(1000.0); // cooldown
		expected.Write<double>(0.0); // minimum distance
		for (const float value : { 1.0f, 2.0f, 3.0f, 0.5f, 0.0f, 0.0f, 1.0f }) expected.Write(value);
		expected.Write<LWOOBJID>(PLAYER);
		expected.Write(78.0f);
	};

	RakNet::BitStream update;
	roller->Serialize(update, false);
	RakNet::BitStream expectedUpdate;
	useBlock(expectedUpdate);
	EXPECT_EQ(Bits(update), Bits(expectedUpdate));
	EXPECT_EQ(update.GetNumberOfBitsUsed(), 1u + 3 * 64 + 7 * 32 + 64 + 32);
	// Sent once
	RakNet::BitStream again;
	roller->Serialize(again, false);
	EXPECT_EQ(Bits(again), "0");

	// A construction while in use: the camera, the skill being fired, the block
	RakNet::BitStream construction;
	roller->Serialize(construction, true);
	RakNet::BitStream expectedConstruction;
	for (int i = 0; i < 6; i++) expectedConstruction.Write(0.0f);
	expectedConstruction.Write<uint32_t>(1655);
	useBlock(expectedConstruction);
	EXPECT_EQ(Bits(construction), Bits(expectedConstruction));

	// Leaving: an update with nobody in it, aim reset
	Exit(player, PLAYER);
	RakNet::BitStream left;
	roller->Serialize(left, false);
	RakNet::BitStream expectedLeft;
	expectedLeft.Write1();
	expectedLeft.Write<double>(0.0);
	expectedLeft.Write<double>(1000.0);
	expectedLeft.Write<double>(0.0);
	for (int i = 0; i < 7; i++) expectedLeft.Write(0.0f);
	expectedLeft.Write<LWOOBJID>(LWOOBJID_EMPTY);
	expectedLeft.Write(78.0f);
	EXPECT_EQ(Bits(left), Bits(expectedLeft));
	RakNet::BitStream idleConstruction;
	roller->Serialize(idleConstruction, true);
	EXPECT_EQ(idleConstruction.GetNumberOfBitsUsed(), 225u);
}

// A CDClient without the launcher tables (stock data): the catapult still seats its user and fires its default skill
TEST_F(RollerUseTests, WithoutTheLaunchersTables) {
	CDClientManager::GetEntriesMutable<CDProjectileLauncherComponentTable>().clear();
	const auto sent = Use(player);
	EXPECT_EQ(roller->GetUserID(), PLAYER);
	EXPECT_EQ(player.possessor->GetPossessable(), CATAPULT);
	EXPECT_EQ(roller->GetProjectileSkill(), RollerComponent::DEFAULT_PROJECTILE_SKILL);
	EXPECT_TRUE(SentGameMessages<GameMessages::UseSkillSet>(sent).empty());
	const auto skills = SentGameMessages<GameMessages::SetActiveProjectileSkill>(sent);
	ASSERT_EQ(skills.size(), 1u);
	EXPECT_EQ(skills[0].skillID, static_cast<int32_t>(RollerComponent::DEFAULT_PROJECTILE_SKILL));
}
