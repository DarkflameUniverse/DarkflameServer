// The behavior editor's commands as a client sends them to a model (CONTROL_BEHAVIORS): what each one does to the
// model's behaviors, the messages it sends back to the editing player and what the model saves.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "AssetManager.h"
#include "BlockDefinitions.h"
#include "Amf3.h"
#include "BitStream.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Database.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Inventory.h"
#include "Item.h"
#include "InventoryComponent.h"
#include "ModelComponent.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "User.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"

#include "TestTempDir.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// The block definitions the server reads from the client's ui/ingame/blocksdef.xml
	const char* BLOCKS_DEF = R"(<?xml version="1.0" encoding="utf-8"?>
<BlockLibrary>
	<Trigger>
		<OnInteract tier="0"><IconPath>x</IconPath></OnInteract>
	</Trigger>
	<Action>
		<Move tier="1">
			<Argument><Name>Distance</Name><Type>Float</Type><DefaultValue>5</DefaultValue><Minimum>1</Minimum><Maximum>40</Maximum></Argument>
		</Move>
		<Say tier="1">
			<Argument><Name>Message</Name><Type>String</Type><DefaultValue>hi</DefaultValue></Argument>
		</Say>
		<Turn tier="1">
			<Argument><Name>Direction</Name><Type>Enumeration</Type><Values><Value>Left</Value><Value>Right</Value><Value>Up</Value></Values><DefaultValue>Right</DefaultValue></Argument>
		</Turn>
	</Action>
</BlockLibrary>
)";

	class BehaviorDatabase : public TestSQLDatabase {
	public:
		std::map<LWOOBJID, std::string> behaviors;
		std::vector<IBehaviors::Info> added;
		IObjectIdTracker::Range GetPersistentIdRange() override { return { 0x20000, 0x7FFFFFFF }; }
		void AddBehavior(const IBehaviors::Info& info) override {
			added.push_back(info);
			behaviors[info.behaviorId] = info.behaviorInfo;
		}
		std::string GetBehavior(const LWOOBJID behaviorId) override {
			const auto it = behaviors.find(behaviorId);
			return it == behaviors.end() ? std::string{} : it->second;
		}
	};

	std::string Dump(const AMFBaseValue& value) {
		switch (value.GetValueType()) {
		case eAmf::String: return "\"" + static_cast<const AMFStringValue&>(value).GetValue() + "\"";
		case eAmf::Double: return std::to_string(static_cast<const AMFDoubleValue&>(value).GetValue());
		case eAmf::Integer: return std::to_string(static_cast<const AMFIntValue&>(value).GetValue());
		case eAmf::True: return "true";
		case eAmf::False: return "false";
		case eAmf::Array: {
			const auto& array = static_cast<const AMFArrayValue&>(value);
			std::string out = "{";
			for (const auto& [key, child] : array.GetAssociative()) out += key + "=" + Dump(*child) + ";";
			out += "[";
			for (const auto& child : array.GetDense()) out += Dump(*child) + ",";
			return out + "]}";
		}
		default: return "?";
		}
	}
}

class ControlBehaviorTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID MODEL = 0x1000000000000300LL;
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;
	static constexpr LOT BEHAVIOR_ITEM = 7965;

	BehaviorDatabase* db{};
	std::unique_ptr<TestTempDir> client;
	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> plaque;
	std::unique_ptr<Entity> model;
	PropertyManagementComponent* property{};
	ModelComponent* modelComponent{};
	InventoryComponent* inventory{};
	CharacterComponent* characterComponent{};

	void SetUp() override {
		SetUpDependencies();
		db = new BehaviorDatabase();
		Database::_setDatabase(db);
		client = std::make_unique<TestTempDir>("blocksdef");
		std::filesystem::create_directories(client->Path() / "res" / "ui" / "ingame");
		std::ofstream(client->Path() / "res" / "CDServer.sqlite").close();
		std::ofstream(client->Path() / "res" / "ui" / "ingame" / "blocksdef.xml", std::ios::binary) << BLOCKS_DEF;
		Game::assetManager = new AssetManager(client->Path());
		BlockDefinitions::Clear();

		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE UGBehaviorSounds (id INTEGER);");
		RegisterLot(BEHAVIOR_ITEM, 1);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(1, 0);

		info.lot = 1;
		user = std::make_unique<User>(ClientAddress(), "player", "key");
		character = std::make_unique<Character>(0x1000000000000001LL, user.get());
		character->UpdateFromDatabase();
		player = std::make_unique<Entity>(PLAYER, info);
		inventory = player->AddComponent<InventoryComponent>(-1);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->InitializeStatisticsFromString("");
		Game::entityManager->_addEntity(player.get());

		info.lot = 3315;
		plaque = std::make_unique<Entity>(PLAQUE, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		property->SetOwnerId(player->GetObjectID());
		info.lot = 14;
		model = std::make_unique<Entity>(MODEL, info);
		modelComponent = model->AddComponent<ModelComponent>(-1);
		property->AddModel(MODEL, 0x0000400000000300LL);
		ClearSent();
	}

	void TearDown() override {
		model.reset();
		plaque.reset();
		Game::entityManager->_removeEntity(player->GetObjectID());
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
		delete Game::assetManager;
		Game::assetManager = nullptr;
		BlockDefinitions::Clear();
		TearDownDependencies();
	}

	static void RegisterLot(const LOT lot, const int32_t stackSize) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = stackSize;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	const std::vector<CapturedPacket>& SentPackets() { return static_cast<dServerMock*>(Game::server)->GetSentPackets(); }
	void ClearSent() { static_cast<dServerMock*>(Game::server)->ClearSentPackets(); }

	// The ids of the model and of each behavior, as M and B1, B2... in the order they were first seen
	std::map<LWOOBJID, std::string> labels;
	std::string Normalize(std::string text) {
		for (const auto& behavior : modelComponent->GetBehaviors()) {
			if (!labels.contains(behavior.GetBehaviorId())) labels[behavior.GetBehaviorId()] = "B" + std::to_string(labels.size() + 1);
		}
		for (const auto& [id, label] : labels) {
			for (auto at = text.find(std::to_string(id)); at != std::string::npos; at = text.find(std::to_string(id), at + label.size())) text.replace(at, std::to_string(id).size(), label);
		}
		const auto model = std::to_string(MODEL);
		for (auto at = text.find(model); at != std::string::npos; at = text.find(model)) text.replace(at, model.size(), "M");
		return text;
	}

	// What the editor was told, as "name:dump of the arguments", in send order
	std::vector<std::string> Told() {
		std::vector<std::string> told;
		for (const auto& packet : SentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			GameMessages::UIMessageServerToSingleClient ui;
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != ui.msgId) continue;
			EXPECT_TRUE(ui.Deserialize(bitStream));
			EXPECT_EQ(target, player->GetObjectID());
			told.push_back(Normalize(ui.strMessageName + ":" + Dump(ui.args)));
		}
		return told;
	}

	// Sends a command as the owner; false when nothing took it
	bool Command(const std::string& command, std::unique_ptr<AMFArrayValue> args, Entity* const sender = nullptr) {
		GameMessages::ControlBehaviors msg;
		msg.target = MODEL;
		msg.command = command;
		msg.args = std::move(args);
		GameMessages::ControlBehaviorsEvent event(std::move(msg));
		event.sysAddr = ClientAddress();
		event.sender = sender ? sender : player.get();
		return model->HandleMsg(event);
	}

	static std::unique_ptr<AMFArrayValue> Args(const LWOOBJID behaviorId = static_cast<LWOOBJID>(-1)) {
		auto args = std::make_unique<AMFArrayValue>();
		if (behaviorId != static_cast<LWOOBJID>(-1)) args->Insert("BehaviorID", std::to_string(behaviorId));
		return args;
	}

	static void Context(AMFArrayValue& args, const double state, const double strip, const char* stateKey = "stateID", const char* stripKey = "stripID") {
		args.Insert(stateKey, state);
		args.Insert(stripKey, strip);
	}

	static void Ui(AMFArrayValue& args, const double x, const double y, const char* key = "ui") {
		auto* ui = args.InsertArray(key);
		ui->Insert("x", x);
		ui->Insert("y", y);
	}

	// A new behavior with a strip of OnInteract then Move(distance), in state 0 strip 1
	LWOOBJID AddStrip(const double distance = 5.0) {
		auto args = Args();
		Context(*args, 0, 1);
		Ui(*args, 10, 20);
		auto* actions = args->InsertArray("strip")->InsertArray("actions");
		actions->PushArray()->Insert("Type", std::string("OnInteract"));
		auto* move = actions->PushArray();
		move->Insert("Type", std::string("Move"));
		move->Insert("Distance", distance);
		ClearSent();
		EXPECT_TRUE(Command("addStrip", std::move(args)));
		return modelComponent->GetBehaviors().empty() ? 0 : modelComponent->GetBehaviors().front().GetBehaviorId();
	}

	std::string Blocks(const LWOOBJID behaviorId) {
		ClearSent();
		EXPECT_TRUE(Command("sendBehaviorBlocksToClient", Args(behaviorId)));
		const auto told = Told();
		EXPECT_EQ(told.size(), 1u);
		return told.empty() ? "" : told[0];
	}

	std::string List() {
		ClearSent();
		EXPECT_TRUE(Command("sendBehaviorListToClient", Args()));
		const auto told = Told();
		EXPECT_EQ(told.size(), 1u);
		return told.empty() ? "" : told[0];
	}
};


TEST_F(ControlBehaviorTests, ListOfAModelWithNoBehaviors) {
	EXPECT_EQ(List(), "UpdateBehaviorList:{behaviors={[]};objectID=\"M\";[]}");
	// the message bytes: the UI message to the editing player's client
	const auto& packets = SentPackets();
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_EQ(packets[0].sysAddr, characterComponent->GetSystemAddress());
	GameMessages::UIMessageServerToSingleClient expected;
	expected.target = player->GetObjectID();
	expected.strMessageName = "UpdateBehaviorList";
	expected.args.Insert("objectID", std::to_string(MODEL));
	expected.args.InsertArray("behaviors");
	EXPECT_PACKET_EQ(FromCapture(packets[0]), StructPacket(expected));
}

// A new behavior's first edit gives it an id from the persistent id range and tells the editor the id and the list
TEST_F(ControlBehaviorTests, AddingAStripMakesABehaviorAndAsksForItsId) {
	const auto id = AddStrip();
	ASSERT_NE(id, 0u);
	ASSERT_NE(id, static_cast<LWOOBJID>(-1));
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 1u);
	EXPECT_EQ(Told(), (std::vector<std::string>{
		"UpdateBehaviorID:{behaviorID=\"B1\";objectID=\"M\";[]}",
		"UpdateBehaviorList:{behaviors={[{id=\"B1\";isLocked=false;isLoot=false;name=\"New Behavior\";[]},]};objectID=\"M\";[]}" }));
	EXPECT_EQ(Blocks(id), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Type=\"OnInteract\";[]},{Distance=5.000000;Type=\"Move\";[]},]};id=1.000000;ui={x=10.000000;y=20.000000;[]};[]},]};[]},]};[]}");
}

// Edits of a behavior that already has its id change it and tell the editor nothing
TEST_F(ControlBehaviorTests, StripEditsChangeTheBehaviorAndSendNothing) {
	const auto id = AddStrip();
	const auto edit = [&](const std::string& command, auto&& fill) {
		auto args = Args(id);
		fill(*args);
		ClearSent();
		EXPECT_TRUE(Command(command, std::move(args))) << command;
		EXPECT_TRUE(SentPackets().empty()) << command;
		return Blocks(id);
	};

	// addAction: a Say block after the first block
	EXPECT_EQ(edit("addAction", [](AMFArrayValue& a) {
		Context(a, 0, 1);
		a.Insert("actionIndex", 1.0);
		auto* action = a.InsertArray("action");
		action->Insert("Type", std::string("Say"));
		action->Insert("Message", std::string("hello"));
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Type=\"OnInteract\";[]},{Message=\"hello\";Type=\"Say\";[]},{Distance=5.000000;Type=\"Move\";[]},]};id=1.000000;ui={x=10.000000;y=20.000000;[]};[]},]};[]},]};[]}");
	// updateAction: the Move block's value
	EXPECT_EQ(edit("updateAction", [](AMFArrayValue& a) {
		Context(a, 0, 1);
		a.Insert("actionIndex", 2.0);
		auto* action = a.InsertArray("action");
		action->Insert("Type", std::string("Move"));
		action->Insert("Distance", 9.0);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Type=\"OnInteract\";[]},{Message=\"hello\";Type=\"Say\";[]},{Distance=9.000000;Type=\"Move\";[]},]};id=1.000000;ui={x=10.000000;y=20.000000;[]};[]},]};[]},]};[]}");
	// rearrangeStrip: the Move block to the front
	EXPECT_EQ(edit("rearrangeStrip", [](AMFArrayValue& a) {
		Context(a, 0, 1);
		a.Insert("srcActionIndex", 2.0);
		a.Insert("dstActionIndex", 0.0);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},{Type=\"OnInteract\";[]},{Message=\"hello\";Type=\"Say\";[]},]};id=1.000000;ui={x=10.000000;y=20.000000;[]};[]},]};[]},]};[]}");
	// updateStripUI
	EXPECT_EQ(edit("updateStripUI", [](AMFArrayValue& a) {
		Context(a, 0, 1);
		Ui(a, 3, 4);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},{Type=\"OnInteract\";[]},{Message=\"hello\";Type=\"Say\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},]};[]},]};[]}");
	// splitStrip: the last block starts strip 2 of state 1
	EXPECT_EQ(edit("splitStrip", [](AMFArrayValue& a) {
		Context(a, 0, 1, "srcStateID", "srcStripID");
		a.Insert("srcActionIndex", 2.0);
		Context(a, 1, 2, "dstStateID", "dstStripID");
		Ui(a, 50, 60, "dstStripUI");
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=1.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},{Type=\"OnInteract\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},]};[]},{id=1.000000;strips={[{actions={[{Message=\"hello\";Type=\"Say\";[]},]};id=2.000000;ui={x=50.000000;y=60.000000;[]};[]},]};[]},]};[]}");
	// migrateActions: the block back to strip 1 of state 0
	EXPECT_EQ(edit("migrateActions", [](AMFArrayValue& a) {
		Context(a, 1, 2, "srcStateID", "srcStripID");
		a.Insert("srcActionIndex", 0.0);
		Context(a, 0, 1, "dstStateID", "dstStripID");
		a.Insert("dstActionIndex", 1.0);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},{Message=\"hello\";Type=\"Say\";[]},{Type=\"OnInteract\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},]};[]},]};[]}");
	// removeActions: the block at index 1
	EXPECT_EQ(edit("removeActions", [](AMFArrayValue& a) {
		Context(a, 0, 1);
		a.Insert("actionIndex", 1.0);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},]};[]},]};[]}");
	// a second strip, then mergeStrips into the first
	EXPECT_EQ(edit("addStrip", [](AMFArrayValue& a) {
		Context(a, 0, 2);
		Ui(a, 70, 80);
		auto* actions = a.InsertArray("strip")->InsertArray("actions");
		actions->PushArray()->Insert("Type", std::string("Turn"));
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},{actions={[{Type=\"Turn\";[]},]};id=2.000000;ui={x=70.000000;y=80.000000;[]};[]},]};[]},]};[]}");
	EXPECT_EQ(edit("mergeStrips", [](AMFArrayValue& a) {
		Context(a, 0, 2, "srcStateID", "srcStripID");
		Context(a, 0, 1, "dstStateID", "dstStripID");
		a.Insert("dstActionIndex", 1.0);
	}), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[{id=0.000000;strips={[{actions={[{Distance=9.000000;Type=\"Move\";[]},{Type=\"Turn\";[]},]};id=1.000000;ui={x=3.000000;y=4.000000;[]};[]},]};[]},]};[]}");
	// removeStrip
	EXPECT_EQ(edit("removeStrip", [](AMFArrayValue& a) { Context(a, 0, 1); }), "UpdateBehaviorBlocks:{BehaviorID=\"B1\";executionState={stateID=0.000000;strips={[]};[]};objectID=\"M\";states={[]};[]}");
}

TEST_F(ControlBehaviorTests, RenameKeepsTheIdAndSendsTheList) {
	const auto id = AddStrip();
	ClearSent();
	auto args = Args(id);
	args->Insert("Name", std::string("Door"));
	EXPECT_TRUE(Command("rename", std::move(args)));
	EXPECT_EQ(modelComponent->GetBehaviors().front().GetName(), "Door");
	EXPECT_EQ(modelComponent->GetBehaviors().front().GetBehaviorId(), id);
	EXPECT_EQ(Told(), (std::vector<std::string>{
		"UpdateBehaviorList:{behaviors={[{id=\"B1\";isLocked=false;isLoot=false;name=\"Door\";[]},]};objectID=\"M\";[]}" }));
	// a rename of a behavior the model has not got makes a new one with that id (the first message of a new behavior
	// may be any of the edits)
	ClearSent();
	auto other = Args(id + 1000);
	other->Insert("Name", std::string("Window"));
	EXPECT_TRUE(Command("rename", std::move(other)));
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 2u);
	EXPECT_EQ(modelComponent->GetBehaviors()[0].GetName(), "Window");
	EXPECT_EQ(modelComponent->GetBehaviors()[0].GetBehaviorId(), id + 1000);
	EXPECT_EQ(modelComponent->GetBehaviors()[1].GetName(), "Door");
}

// A behavior put on the model from the editor's list (add) is loaded from the database by its id; the first edit makes
// it a new one with its own id (the stored one stays)
TEST_F(ControlBehaviorTests, AddedBehaviorsAreLoadedAndTheFirstEditMakesANewOne) {
	const auto stored = AddStrip();
	const auto xml = modelComponent->GetBehaviorsForSave()[0].second;
	ASSERT_FALSE(xml.empty());
	modelComponent->UpdatePendingBehaviorId(stored, stored); // (no change)
	// the model has it; take it off to the database and add it again at index 0
	db->behaviors[stored] = xml;
	{
		auto args = Args(stored);
		args->Insert("BehaviorIndex", 0.0);
		EXPECT_TRUE(Command("remove", std::move(args)));
	}
	ASSERT_TRUE(modelComponent->GetBehaviors().empty());

	ClearSent();
	auto args = Args(stored);
	args->Insert("BehaviorIndex", 0.0);
	EXPECT_TRUE(Command("add", std::move(args)));
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 1u);
	EXPECT_EQ(modelComponent->GetBehaviors()[0].GetBehaviorId(), stored);
	EXPECT_EQ(Told(), (std::vector<std::string>{
		"UpdateBehaviorList:{behaviors={[{id=\"B1\";isLocked=false;isLoot=false;name=\"New Behavior\";[]},]};objectID=\"M\";[]}" }));
	// the same behavior again is not added twice
	ClearSent();
	auto again = Args(stored);
	again->Insert("BehaviorIndex", 0.0);
	EXPECT_TRUE(Command("add", std::move(again)));
	EXPECT_EQ(modelComponent->GetBehaviors().size(), 1u);

	// the first edit gives it a new id and tells the editor
	ClearSent();
	auto edit = Args(stored);
	Context(*edit, 0, 1);
	edit->Insert("actionIndex", 1.0);
	auto* action = edit->InsertArray("action");
	action->Insert("Type", std::string("Say"));
	action->Insert("Message", std::string("hi"));
	EXPECT_TRUE(Command("addAction", std::move(edit)));
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 1u);
	const auto fresh = modelComponent->GetBehaviors()[0].GetBehaviorId();
	EXPECT_NE(fresh, stored);
	const auto told = Told();
	ASSERT_EQ(told.size(), 2u);
	EXPECT_EQ(told[0], "UpdateBehaviorID:{behaviorID=\"B2\";objectID=\"M\";[]}");
	EXPECT_EQ(told[1], "UpdateBehaviorList:{behaviors={[{id=\"B2\";isLocked=false;isLoot=false;name=\"New Behavior\";[]},]};objectID=\"M\";[]}");
	// a second edit does not ask again
	ClearSent();
	auto second = Args(fresh);
	Context(*second, 0, 1);
	second->Insert("actionIndex", 1.0);
	EXPECT_TRUE(Command("removeActions", std::move(second)));
	EXPECT_TRUE(SentPackets().empty());
}

// "moveToInventory" gives the behavior back as an item; "remove" drops it and tells the editor it was removed. Both keep
// what the behavior was in the database for the player to add again, and send the list.
TEST_F(ControlBehaviorTests, MoveToInventoryKeepsTheBehaviorAsAnItemAndRemoveDoesNot) {
	const auto first = AddStrip();
	const auto rename = [&](const LWOOBJID id, const char* name) {
		auto args = Args(id);
		args->Insert("Name", std::string(name));
		EXPECT_TRUE(Command("rename", std::move(args)));
	};
	rename(first, "First");
	const auto second = [&] {
		const auto before = modelComponent->GetBehaviors().size();
		AddStrip(7.0);
		EXPECT_EQ(modelComponent->GetBehaviors().size(), before + 1);
		return modelComponent->GetBehaviors().front().GetBehaviorId(); // newest first
	}();
	rename(second, "Second");
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 2u);
	ASSERT_EQ(modelComponent->GetBehaviors()[0].GetBehaviorId(), second);

	// moveToInventory (index 1: the first one)
	ClearSent();
	auto move = Args(first);
	move->Insert("BehaviorIndex", 1.0);
	EXPECT_TRUE(Command("moveToInventory", std::move(move)));
	ASSERT_EQ(modelComponent->GetBehaviors().size(), 1u);
	EXPECT_EQ(modelComponent->GetBehaviors()[0].GetBehaviorId(), second);
	EXPECT_EQ(Told(), (std::vector<std::string>{
		"UpdateBehaviorList:{behaviors={[{id=\"B1\";isLocked=false;isLoot=false;name=\"Second\";[]},]};objectID=\"M\";[]}" }));
	ASSERT_EQ(db->added.size(), 1u);
	EXPECT_EQ(db->added[0].behaviorId, first);
	EXPECT_EQ(db->added[0].characterId, player->GetObjectID());
	EXPECT_NE(db->added[0].behaviorInfo.find("<Behavior"), std::string::npos);
	auto* const bag = inventory->GetInventory(eInventoryType::BEHAVIORS);
	ASSERT_NE(bag, nullptr);
	EXPECT_EQ(bag->GetLotCount(BEHAVIOR_ITEM), 1u);
	for (const auto& [itemId, item] : bag->GetItems()) {
		EXPECT_EQ(item->GetLot(), BEHAVIOR_ITEM);
		EXPECT_EQ(item->GetSubKey(), first);
	}

	// remove (index 0: the second one): no item, and the editor is told it is removed
	ClearSent();
	auto remove = Args(second);
	remove->Insert("BehaviorIndex", 0.0);
	EXPECT_TRUE(Command("remove", std::move(remove)));
	EXPECT_TRUE(modelComponent->GetBehaviors().empty());
	EXPECT_EQ(Told(), (std::vector<std::string>{
		"BehaviorRemoved:{BehaviorID=\"B1\";[]}",
		"UpdateBehaviorList:{behaviors={[]};objectID=\"M\";[]}" }));
	ASSERT_EQ(db->added.size(), 2u);
	EXPECT_EQ(db->added[1].behaviorId, second);
	EXPECT_EQ(bag->GetLotCount(BEHAVIOR_ITEM), 1u);

	// an index that is not that behavior's removes nothing
	ClearSent();
	const auto kept = AddStrip();
	auto wrong = Args(kept);
	wrong->Insert("BehaviorIndex", 3.0);
	EXPECT_TRUE(Command("remove", std::move(wrong)));
	EXPECT_EQ(modelComponent->GetBehaviors().size(), 1u);
}

TEST_F(ControlBehaviorTests, ModelTypeIsSetOnTheModel) {
	auto args = std::make_unique<AMFArrayValue>();
	args->Insert("ModelType", 3.0);
	EXPECT_TRUE(Command("modelTypeChanged", std::move(args)));
	EXPECT_EQ(model->GetVar<int32_t>(u"modelType"), 3);
	EXPECT_TRUE(SentPackets().empty());
	// without a type nothing changes
	EXPECT_TRUE(Command("modelTypeChanged", std::make_unique<AMFArrayValue>()));
	EXPECT_EQ(model->GetVar<int32_t>(u"modelType"), 3);
}

TEST_F(ControlBehaviorTests, UnknownAndEmptyCommandsDoNothing) {
	AddStrip();
	ClearSent();
	EXPECT_TRUE(Command("toggleExecutionUpdates", std::make_unique<AMFArrayValue>()));
	EXPECT_TRUE(Command("noSuchCommand", std::make_unique<AMFArrayValue>()));
	EXPECT_TRUE(Command("", std::make_unique<AMFArrayValue>()));
	EXPECT_TRUE(SentPackets().empty());
	EXPECT_EQ(modelComponent->GetBehaviors().size(), 1u);
}

// A message the client built wrongly (no state or strip) is refused with an exception and changes nothing
TEST_F(ControlBehaviorTests, MalformedEditsChangeNothing) {
	const auto id = AddStrip();
	const auto before = Blocks(id);
	for (const std::string command : { "addAction", "updateAction", "removeActions", "rearrangeStrip", "splitStrip", "mergeStrips", "migrateActions", "removeStrip", "updateStripUI" }) {
		ClearSent();
		EXPECT_ANY_THROW(Command(command, Args(id))) << command;
		EXPECT_TRUE(SentPackets().empty()) << command;
	}
	EXPECT_EQ(Blocks(id), before);
}

// Blocks of a behavior the model has not got: only the ids
TEST_F(ControlBehaviorTests, BlocksOfAnUnknownBehavior) {
	const LWOOBJID unknown = 0x1000000000009999LL;
	EXPECT_EQ(Blocks(unknown), "UpdateBehaviorBlocks:{BehaviorID=\"" + std::to_string(unknown) + "\";objectID=\"M\";[]}");
}

// What the model saves of its behaviors, and loading it again (the model's config lists the behavior ids)
TEST_F(ControlBehaviorTests, SavedBehaviorsLoadBackTheSame) {
	const auto first = AddStrip();
	const auto second = AddStrip(11.0);
	ASSERT_NE(first, second);
	auto saved = modelComponent->GetBehaviorsForSave();
	EXPECT_EQ(saved[0].first, second); // newest first
	EXPECT_EQ(saved[1].first, first);
	EXPECT_EQ(saved[2].first, 0u);
	EXPECT_TRUE(saved[2].second.empty());
	EXPECT_FALSE(saved[0].second.empty());
	EXPECT_NE(saved[0].second.find("<Behavior"), std::string::npos);
	const auto blocks = std::map<LWOOBJID, std::string>{ { first, Blocks(first) }, { second, Blocks(second) } };

	// the database holds what was saved; a model made from the config
	for (const auto& [id, xml] : saved) if (id != 0) db->behaviors[id] = xml;
	info.lot = 14;
	Entity reloaded(0x1000000000000310LL, info);
	auto* const component = reloaded.AddComponent<ModelComponent>(-1);
	reloaded.SetVar<std::string>(u"userModelBehaviors", std::to_string(second) + "," + std::to_string(first));
	component->LoadConfigData();
	ASSERT_EQ(component->GetBehaviors().size(), 2u);
	EXPECT_EQ(component->GetBehaviors()[0].GetBehaviorId(), second);
	EXPECT_EQ(component->GetBehaviors()[1].GetBehaviorId(), first);
	EXPECT_EQ(component->GetBehaviorsForSave(), saved);

	// the editor sees the same blocks (the reloaded model is a new object, so its id is the only difference)
	AMFArrayValue list;
	component->SendBehaviorListToClient(list);
	AMFArrayValue blocksOfFirst;
	component->SendBehaviorBlocksToClient(first, blocksOfFirst);
	auto expected = blocks.at(first);
	const auto object = Normalize("\"" + std::to_string(MODEL) + "\"");
	std::string actual = Normalize(Dump(blocksOfFirst));
	const auto reloadedId = std::to_string(reloaded.GetObjectID());
	for (auto at = actual.find(reloadedId); at != std::string::npos; at = actual.find(reloadedId)) actual.replace(at, reloadedId.size(), "M");
	// (the strip ids are not saved: a loaded strip is strip 0)
	for (auto at = expected.find("id=1.000000;ui"); at != std::string::npos; at = expected.find("id=1.000000;ui")) expected.replace(at, 14, "id=0.000000;ui");
	EXPECT_EQ("UpdateBehaviorBlocks:" + actual, expected);
	// a behavior id the database has nothing for is still listed, with nothing in it
	Entity missing(0x1000000000000311LL, info);
	auto* const missingComponent = missing.AddComponent<ModelComponent>(-1);
	missing.SetVar<std::string>(u"userModelBehaviors", "0,notanumber,,1152921504606990000");
	missingComponent->LoadConfigData();
	EXPECT_EQ(missingComponent->GetBehaviors().size(), 1u);
	EXPECT_TRUE(missingComponent->GetBehaviors()[0].GetBehaviorId() == 1152921504606990000ULL);
}

// More than five behaviors are not allowed: a sixth strip is dropped
TEST_F(ControlBehaviorTests, AtMostFiveBehaviors) {
	for (int i = 0; i < 6; i++) AddStrip(static_cast<double>(i + 1));
	EXPECT_EQ(modelComponent->GetBehaviors().size(), 5u);
}

// The definitions are read from the client's file the first time an editor command needs them
TEST_F(ControlBehaviorTests, TheBlockDefinitionsAreReadOnTheFirstCommand) {
	EXPECT_FALSE(BlockDefinitions::Loaded());
	EXPECT_TRUE(Command("sendBehaviorListToClient", Args()));
	EXPECT_TRUE(BlockDefinitions::Loaded());
	EXPECT_EQ(Told().size(), 1u);
	const auto move = BlockDefinitions::Get("Move");
	ASSERT_TRUE(move.has_value());
	EXPECT_EQ(move->GetDefaultValue(), "5");
	EXPECT_EQ(move->GetMinimumValue(), 1.0f);
	EXPECT_EQ(move->GetMaximumValue(), 40.0f);
}

// Without the client's block definitions no command does anything (the values cannot be checked)
TEST_F(ControlBehaviorTests, NothingIsDoneWithoutTheBlockDefinitions) {
	std::filesystem::remove(client->Path() / "res" / "ui" / "ingame" / "blocksdef.xml");
	BlockDefinitions::Clear();
	EXPECT_TRUE(Command("sendBehaviorListToClient", Args()));
	auto args = Args();
	Context(*args, 0, 1);
	Ui(*args, 10, 20);
	args->InsertArray("strip")->InsertArray("actions")->PushArray()->Insert("Type", std::string("OnInteract"));
	EXPECT_TRUE(Command("addStrip", std::move(args)));
	EXPECT_TRUE(SentPackets().empty());
	EXPECT_TRUE(modelComponent->GetBehaviors().empty());
	EXPECT_FALSE(BlockDefinitions::Loaded());
}

// With no client files at all the model takes no commands either (and nothing crashes)
TEST_F(ControlBehaviorTests, NothingIsDoneWithoutAClient) {
	delete Game::assetManager;
	Game::assetManager = nullptr;
	BlockDefinitions::Clear();
	EXPECT_TRUE(Command("sendBehaviorListToClient", Args()));
	EXPECT_TRUE(SentPackets().empty());
}

TEST_F(ControlBehaviorTests, BlockDefinitionsFromAFile) {
	std::istringstream file(BLOCKS_DEF);
	ASSERT_TRUE(BlockDefinitions::Parse(file));
	EXPECT_TRUE(BlockDefinitions::Loaded());
	// a string is at most 50 characters
	const auto say = BlockDefinitions::Get("Say");
	ASSERT_TRUE(say.has_value());
	EXPECT_EQ(say->GetDefaultValue(), "hi");
	EXPECT_EQ(say->GetMaximumValue(), 50.0f);
	// an enumeration is its values' indexes: the default Right is 1
	const auto turn = BlockDefinitions::Get("Turn");
	ASSERT_TRUE(turn.has_value());
	EXPECT_EQ(turn->GetDefaultValue(), "1.000000");
	EXPECT_EQ(turn->GetMinimumValue(), 0.0f);
	EXPECT_EQ(turn->GetMaximumValue(), 2.0f);
	// a block without a value is defined with nothing in it
	const auto interact = BlockDefinitions::Get("OnInteract");
	ASSERT_TRUE(interact.has_value());
	EXPECT_EQ(interact->GetMaximumValue(), 0.0f);
	EXPECT_FALSE(BlockDefinitions::Get("NoSuchBlock").has_value());
	EXPECT_FALSE(BlockDefinitions::Get("").has_value());
}

TEST_F(ControlBehaviorTests, UnreadableBlockDefinitionsLoadNothing) {
	std::istringstream broken("<BlockLibrary><Action><Move>");
	EXPECT_FALSE(BlockDefinitions::Parse(broken));
	EXPECT_FALSE(BlockDefinitions::Loaded());
	std::istringstream empty("");
	EXPECT_FALSE(BlockDefinitions::Parse(empty));
	EXPECT_FALSE(BlockDefinitions::Loaded());
}

// A block with a value type the server does not know is skipped, and so is the rest of its definition; the blocks
// after it are still read (comments are left out first)
TEST_F(ControlBehaviorTests, UnsupportedBlocksAreSkipped) {
	std::istringstream file(
		"<BlockLibrary>\n<!-- a comment\n spanning lines -->\n<Action>\n"
		"<Odd><Argument><Name>X</Name><Type>Colour</Type></Argument></Odd>\n"
		"<Pick><Argument><Name>X</Name><Type>Enumeration</Type></Argument></Pick>\n"
		"<Ok><Argument><Name>X</Name><Type>Integer</Type><Maximum>9</Maximum></Argument></Ok>\n"
		"</Action></BlockLibrary>\n");
	ASSERT_TRUE(BlockDefinitions::Parse(file));
	ASSERT_TRUE(BlockDefinitions::Get("Ok").has_value());
	EXPECT_EQ(BlockDefinitions::Get("Ok")->GetMaximumValue(), 9.0f);
	EXPECT_TRUE(BlockDefinitions::Get("Odd").has_value());
	EXPECT_TRUE(BlockDefinitions::Get("Pick").has_value());
}
