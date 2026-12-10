#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BBBComponent.h"
#include "BuildBorderComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Item.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "InventoryComponent.h"
#include "ModularBuildComponent.h"
#include "EntityManager.h"
#include "BuildingMessages.h"
#include "GameMessages.h"
#include "PlayerManager.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "BuildModeTestUtils.h"
#include "SimplePhysicsComponent.h"
#include "PropertyEditorComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "CppScripts.h"
#include "dZoneManager.h"
#include "LUTriggers.h"
#include "TriggerComponent.h"
#include "eTriggerCommandType.h"
#include "eTriggerEventType.h"

using namespace GameMessageTestUtils;

// The messages a client sends while building. Those addressed to the property's plaque act only for a player that may
// build on the property; those addressed to a build border only for a player that used it; the rest only for the player
// that sent them.
class BuildingReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID OWNER = 0x1000000000000001LL;
	static constexpr LWOOBJID VISITOR = 0x1000000000000002LL;
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;

	std::unique_ptr<Entity> owner;
	std::unique_ptr<Entity> visitor;
	std::unique_ptr<Entity> plaque;
	PropertyManagementComponent* property{};
	std::unique_ptr<Character> ownerCharacter;
	std::unique_ptr<Character> visitorCharacter;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		info.lot = 1; // a player
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		owner = std::make_unique<Entity>(OWNER, info);
		owner->AddComponent<InventoryComponent>(-1);
		owner->AddComponent<BBBComponent>(0);
		owner->AddComponent<PropertyEditorComponent>(-1);
		ownerCharacter = std::make_unique<Character>(1, nullptr);
		owner->SetCharacter(ownerCharacter.get());
		owner->AddComponent<CharacterComponent>(-1, ownerCharacter.get(), ClientAddress())->InitializeStatisticsFromString("");
		visitor = std::make_unique<Entity>(VISITOR, info);
		visitor->AddComponent<InventoryComponent>(-1);
		visitor->AddComponent<BBBComponent>(0);
		visitor->AddComponent<PropertyEditorComponent>(-1);
		visitorCharacter = std::make_unique<Character>(2, nullptr);
		visitor->SetCharacter(visitorCharacter.get());
		visitor->AddComponent<CharacterComponent>(-1, visitorCharacter.get(), ClientAddress())->InitializeStatisticsFromString("");
		info.lot = 3315;
		plaque = std::make_unique<Entity>(PLAQUE, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		property->SetOwnerId(OWNER);
	}

	void TearDown() override {
		plaque.reset();
		owner->SetCharacter(nullptr);
		visitor->SetCharacter(nullptr);
		owner.reset();
		visitor.reset();
		ownerCharacter.reset();
		visitorCharacter.reset();
		TearDownDependencies();
	}

	// Delivers a message to `target` as a client sending it as `sender` (nullptr: an address with no player), the way
	// Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	size_t Sent() { return static_cast<dServerMock*>(Game::server)->GetSentPackets().size(); }
	void ClearSent() { static_cast<dServerMock*>(Game::server)->ClearSentPackets(); }
};

// The plaque answers a start of building with the same item, to the player that sent it and may build here
TEST_F(BuildingReceivedTests, TheThinkingHatStartsBuildingOnlyForABuilder) {
	GameMessages::StartBuildingWithItem start;
	start.sourceLot = 6086;
	ClearSent();

	EXPECT_FALSE(Deliver(start, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(start, *plaque, nullptr));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(property->IsArranging(*visitor));

	EXPECT_TRUE(Deliver(start, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	EXPECT_TRUE(property->IsArranging(*owner));

	// an object that is not a plaque has no one to answer
	EXPECT_FALSE(Deliver(start, *owner, owner.get()));
}

// Picking something new to arrange starts arranging again only for a player the plaque answered before and that may
// still build; leaving ends it for anyone, and no one but the player that sent it is heard
TEST_F(BuildingReceivedTests, ArrangingAtThePlaqueGoesOnOnlyForAnArranger) {
	GameMessages::DoneArrangingWithItem pick;
	pick.newSourceType = 4;
	GameMessages::DoneArrangingWithItem leave;
	leave.newSourceType = 0;
	ClearSent();

	// never started: handled (the items go back), nothing sent
	EXPECT_TRUE(Deliver(pick, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(Deliver(pick, *plaque, nullptr));

	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *plaque, owner.get()));
	EXPECT_EQ(Sent(), 1u);

	// a visitor who is not arranging is not answered, and cannot end the owner's arranging
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *plaque, visitor.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_TRUE(Deliver(leave, *plaque, visitor.get()));
	EXPECT_TRUE(property->IsArranging(*owner));

	EXPECT_TRUE(Deliver(leave, *plaque, owner.get()));
	EXPECT_FALSE(property->IsArranging(*owner));
	EXPECT_EQ(Sent(), 0u);
}

class BuildBorderTests : public BuildingReceivedTests {
protected:
	static constexpr LWOOBJID BORDER = 0x0000400000000009LL;
	std::unique_ptr<Entity> border;
	BuildBorderComponent* borderComponent{};

	void SetUp() override {
		BuildingReceivedTests::SetUp();
		info.lot = 9980;
		border = std::make_unique<Entity>(BORDER, info);
		borderComponent = border->AddComponent<BuildBorderComponent>(-1);
		border->AddComponent<ModularBuildComponent>(-1);
	}

	void TearDown() override {
		border.reset();
		BuildingReceivedTests::TearDown();
	}
};

TEST_F(BuildBorderTests, ArrangingAtTheBorderGoesOnOnlyForAPlayerWhoUsedIt) {
	GameMessages::DoneArrangingWithItem pick;
	pick.newSourceType = 4;
	GameMessages::DoneArrangingWithItem leave;
	leave.newSourceType = 0;
	ClearSent();

	EXPECT_TRUE(Deliver(pick, *border, owner.get()));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_FALSE(Deliver(pick, *border, nullptr));

	borderComponent->AddUser(*owner);
	EXPECT_TRUE(Deliver(pick, *border, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	ClearSent();
	EXPECT_TRUE(Deliver(pick, *border, visitor.get()));
	EXPECT_EQ(Sent(), 0u);

	EXPECT_TRUE(Deliver(leave, *border, owner.get()));
	EXPECT_FALSE(borderComponent->HasUser(*owner));
}

// A finished modular build is taken from a player who used the border, for that player only
TEST_F(BuildBorderTests, AModularBuildIsFinishedOnlyByAPlayerWhoUsedTheBorder) {
	GameMessages::ModularBuildFinish finish;
	finish.modules = { 1, 2, 3 };
	ClearSent();

	EXPECT_FALSE(Deliver(finish, *border, owner.get()));
	EXPECT_EQ(Sent(), 0u);

	borderComponent->AddUser(*owner);
	EXPECT_FALSE(Deliver(finish, *border, visitor.get()));
	EXPECT_FALSE(Deliver(finish, *border, nullptr));
	EXPECT_FALSE(Deliver(finish, *plaque, owner.get())); // not a border
	EXPECT_EQ(Sent(), 0u);

	// the parts are not in the player's inventory: they are taken out of the build
	EXPECT_TRUE(Deliver(finish, *border, owner.get()));
	EXPECT_EQ(Sent(), 2u);
}

// Going into build mode at the plaque needs a player that may build and that the plaque started arranging for; they must
// name themselves, and going out is always possible
TEST_F(BuildingReceivedTests, BuildModeAtThePlaqueNeedsABuilderTheStartAndTheirOwnName) {
	GameMessages::SetBuildMode mode;
	mode.start = true;
	mode.playerId = OWNER;
	ClearSent();

	EXPECT_FALSE(Deliver(mode, *plaque, owner.get())); // no start of arranging yet
	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	ClearSent();
	EXPECT_FALSE(Deliver(mode, *plaque, visitor.get())); // names another player
	EXPECT_FALSE(Deliver(mode, *plaque, nullptr));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_EQ(Sent(), 0u);

	EXPECT_TRUE(Deliver(mode, *plaque, owner.get()));
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_EQ(Sent(), 1u);

	// a visitor names themselves but may not build here
	mode.playerId = VISITOR;
	EXPECT_FALSE(Deliver(mode, *plaque, visitor.get()));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*visitor));
	// going out needs nothing but the name
	mode.start = false;
	EXPECT_TRUE(Deliver(mode, *plaque, visitor.get()));
	mode.playerId = OWNER;
	EXPECT_FALSE(Deliver(mode, *plaque, visitor.get()));
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_TRUE(Deliver(mode, *plaque, owner.get()));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
}

TEST_F(BuildBorderTests, BuildModeAtTheBorderNeedsAPlayerWhoUsedItAndTheirOwnName) {
	GameMessages::SetBuildMode mode;
	mode.start = true;
	mode.playerId = OWNER;
	ClearSent();

	EXPECT_FALSE(Deliver(mode, *border, owner.get()));
	borderComponent->AddUser(*owner);
	EXPECT_FALSE(Deliver(mode, *border, visitor.get()));
	EXPECT_FALSE(Deliver(mode, *border, nullptr));
	EXPECT_EQ(Sent(), 0u);
	EXPECT_TRUE(Deliver(mode, *border, owner.get()));
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_EQ(Sent(), 1u);

	mode.start = false;
	EXPECT_TRUE(Deliver(mode, *border, owner.get()));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
}

// A player's own messages about leaving build mode: only from that player, to that player
TEST_F(BuildingReceivedTests, BuildModeSetAndExitAreOnlyHeardFromThePlayerThemselves) {
	GameMessages::BuildModeSet set;
	set.start = true;
	EXPECT_FALSE(Deliver(set, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(set, *owner, nullptr));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_TRUE(Deliver(set, *owner, owner.get()));
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	set.start = false;
	EXPECT_TRUE(Deliver(set, *owner, owner.get()));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));

	GameMessages::BuildExitConfirmation exit;
	exit.playerID = OWNER;
	EXPECT_TRUE(Deliver(exit, *owner, owner.get()));
	EXPECT_FALSE(Deliver(exit, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(exit, *owner, nullptr));
	exit.playerID = VISITOR; // names another player
	EXPECT_FALSE(Deliver(exit, *owner, owner.get()));
}

// Brick by brick building: the player's own messages, to the player that sent them
TEST_F(BuildingReceivedTests, BrickByBrickMessagesAreOnlyHeardFromThePlayerThemselves) {
	GameMessages::BBBLoadItemRequest load;
	load.itemID = 0x1000000000000999LL;
	GameMessages::FetchModelMetadataRequest fetch;
	fetch.ugID = 0x1000000000000998LL;
	GameMessages::SetBBBAutosave autosave; // nothing to keep
	GameMessages::ActivateBrickMode leave;
	leave.enterFlag = false;

	ClearSent();
	EXPECT_FALSE(Deliver(load, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(load, *owner, nullptr));
	EXPECT_FALSE(Deliver(fetch, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(fetch, *owner, nullptr));
	EXPECT_FALSE(Deliver(autosave, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(leave, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(leave, *owner, nullptr));
	EXPECT_EQ(Sent(), 0u);

	// a model the player does not have: the client is told the load failed
	EXPECT_TRUE(Deliver(load, *owner, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	ClearSent();
	EXPECT_TRUE(Deliver(fetch, *owner, owner.get()));
	EXPECT_EQ(Sent(), 1u);
	EXPECT_TRUE(Deliver(autosave, *owner, owner.get()));
	EXPECT_TRUE(Deliver(leave, *owner, owner.get()));
}

// Any player may report a model or a property to any object; the report is always from the player that sent it
TEST_F(BuildingReceivedTests, ReportsAreTakenFromAnyPlayerToAnyObject) {
	GameMessages::ReportOffensiveModel model;
	model.description = u"a model";
	model.offensiveObjectID = 0x1000000000000500LL;
	GameMessages::ReportOffensiveProperty property;
	property.description = u"a property";
	property.propertyPlaqueObjectID = PLAQUE;

	// any object (every object registers the entity's own messages when it is initialized)
	info.lot = 999;
	Entity object(0x0000400000000500LL, info);
	object.Initialize();
	Entity player(0x1000000000000503LL, info);
	player.Initialize();
	for (auto* const target : { &object, &player }) {
		EXPECT_TRUE(Deliver(model, *target, visitor.get()));
		EXPECT_TRUE(Deliver(property, *target, visitor.get()));
	}
	// an address with no player cannot report
	EXPECT_FALSE(Deliver(model, object, nullptr));
	EXPECT_FALSE(Deliver(property, object, nullptr));
	// and a send of the server's own is not a report
	GameMessages::NetGameMsgEvent<GameMessages::ReportOffensiveModel> internal(model);
	internal.sender = visitor.get();
	EXPECT_FALSE(object.HandleMsg(internal));
}

// The requests that name only the sender's own items are heard from any object's address, but only act for the player
// that sent them: a message from nobody, or a server's own send, does nothing
TEST_F(BuildingReceivedTests, OwnItemRequestsAreTakenFromAnyPlayerToAnyObject) {
	GameMessages::ModularBuildMoveAndEquip move;
	move.templateID = 8092;
	GameMessages::ModularBuildConvertModel convert;
	convert.modelID = 0x1000000000000900LL;
	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = 0x1000000000000901LL;

	info.lot = 999;
	Entity object(0x0000400000000501LL, info);
	object.Initialize();
	Entity player(0x1000000000000504LL, info);
	player.Initialize();
	for (auto* const target : { &object, &player }) {
		EXPECT_TRUE(Deliver(move, *target, visitor.get()));
		EXPECT_TRUE(Deliver(convert, *target, visitor.get()));
		EXPECT_TRUE(Deliver(unUse, *target, visitor.get()));
	}
	// an address with no player
	EXPECT_FALSE(Deliver(move, object, nullptr));
	EXPECT_FALSE(Deliver(convert, object, nullptr));
	EXPECT_FALSE(Deliver(unUse, object, nullptr));
	// a send of the server's own
	GameMessages::NetGameMsgEvent<GameMessages::ModularBuildMoveAndEquip> internal(move);
	internal.sender = visitor.get();
	EXPECT_FALSE(object.HandleMsg(internal));
}

// The built car moves for the player that sent the message, whichever object it was addressed to
TEST_F(BuildingReceivedTests, ModularBuildMoveActsOnTheSendersInventoryOnly) {
	constexpr LOT CAR = 8092;
	const auto componentID = 96000u + CAR;
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(CAR), componentID);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(CAR), componentID);
	CDItemComponent component{};
	component.id = componentID;
	component.stackSize = 1;
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	auto* const visitorInventory = visitor->GetComponent<InventoryComponent>();
	auto* const ownerInventory = owner->GetComponent<InventoryComponent>();
	new Item(0x7001, CAR, visitorInventory->GetInventory(eInventoryType::TEMP_MODELS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	new Item(0x7002, CAR, ownerInventory->GetInventory(eInventoryType::TEMP_MODELS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);

	info.lot = 999;
	Entity object(0x0000400000000502LL, info);
	object.Initialize();
	GameMessages::ModularBuildMoveAndEquip move;
	move.templateID = CAR;
	EXPECT_TRUE(Deliver(move, object, visitor.get()));
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::MODELS)->GetLotCount(CAR), 1u);
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::TEMP_MODELS)->GetLotCount(CAR), 0u);
	EXPECT_EQ(ownerInventory->GetInventory(eInventoryType::TEMP_MODELS)->GetLotCount(CAR), 1u);
	EXPECT_EQ(ownerInventory->GetInventory(eInventoryType::MODELS)->GetLotCount(CAR), 0u);
}

// A player's build session at a border ends with the player (disconnect or zone change) and with the border
TEST_F(BuildBorderTests, TheSessionEndsWhenThePlayerLeavesOrTheBorderGoes) {
	borderComponent->AddUser(*owner);
	borderComponent->AddUser(*visitor);
	BuildBorderComponent::OnPlayerRemoved(*owner);
	EXPECT_FALSE(borderComponent->HasUser(*owner));
	EXPECT_TRUE(borderComponent->HasUser(*visitor));

	// every border, not only one
	info.lot = 9980;
	Entity other(0x000040000000000ALL, info);
	auto* const otherBorder = other.AddComponent<BuildBorderComponent>(-1);
	otherBorder->AddUser(*visitor);
	BuildBorderComponent::OnPlayerRemoved(*visitor);
	EXPECT_FALSE(otherBorder->HasUser(*visitor));
	EXPECT_FALSE(borderComponent->HasUser(*visitor));

	// a border that is gone is no longer visited (the player leaving afterwards is harmless)
	border.reset();
	BuildBorderComponent::OnPlayerRemoved(*owner);
}

// Destroying a player entity (what a disconnect and a zone change do) takes them off the borders
TEST_F(BuildBorderTests, ADestroyedPlayerIsOffTheBorders) {
	info.lot = 1;
	constexpr LWOOBJID PLAYER = 0x1000000000000020LL;
	Character character(3, nullptr);
	auto player = std::make_unique<Entity>(PLAYER, info);
	player->AddComponent<CharacterComponent>(-1, &character, ClientAddress());
	ASSERT_TRUE(player->IsPlayer());
	borderComponent->AddUser(*player);
	EXPECT_TRUE(borderComponent->HasUser(*player));
	player.reset();
	Entity again(PLAYER, info);
	EXPECT_FALSE(borderComponent->HasUser(again));
}

// A player's object destroyed while arranging at the plaque (a disconnect or a zone change): they are no longer
// arranging there
TEST_F(BuildingReceivedTests, ADestroyedPlayerIsNoLongerArranging) {
	GameMessages::StartBuildingWithItem start;
	start.sourceLot = 6086;
	ASSERT_TRUE(Deliver(start, *plaque, owner.get()));
	ASSERT_TRUE(property->IsArranging(*owner));
	PlayerManager::AddPlayer(owner.get()); // in the world, as a login makes them
	owner->SetCharacter(nullptr);
	owner.reset();
	Entity again(OWNER, info);
	EXPECT_FALSE(property->IsArranging(again));
	owner = std::make_unique<Entity>(OWNER, info);
}

namespace {
	// The zone control object's script: what it hears of build mode and the property editor, in order
	class BuildModeRecorder : public CppScripts::Script {
	public:
		std::vector<std::string> log;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&BuildModeRecorder::OnFireEventServerSide>();
		}
		void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
			const auto* const sender = event.sender;
			log.push_back(GeneralUtils::UTF16ToWTF8(event.msg.args) + "@" + (sender ? std::to_string(sender->GetObjectID()) : "none"));
		}
		void OnZonePropertyEditBegin(Entity* self) override { log.push_back("PropertyEditBegin"); }
		void OnZonePropertyEditEnd(Entity* self) override { log.push_back("PropertyEditEnd"); }
	};
}

// Build mode events and answers, pinned against the code that kept the mode on the character
class BuildModeTests : public BuildingReceivedTests {
protected:
	static constexpr LWOOBJID ZONE_CONTROL = 0x3FFFFFFFFFFELL;
	std::unique_ptr<Entity> zoneControl;
	BuildModeRecorder recorder;

	void SetUp() override {
		BuildingReceivedTests::SetUp();
		// where the player stands, and the entity the server's events name as theirs
		owner->AddComponent<SimplePhysicsComponent>(-1);
		ownerCharacter->SetEntity(owner.get());
		info.lot = 2365;
		zoneControl = std::make_unique<Entity>(ZONE_CONTROL, info);
		zoneControl->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&recorder);
		Game::zoneManager->_setZoneControlObject(zoneControl.get());
	}

	void TearDown() override {
		Game::zoneManager->_setZoneControlObject(nullptr);
		ownerCharacter->SetEntity(nullptr);
		zoneControl.reset();
		BuildingReceivedTests::TearDown();
	}

	// The packets of one message the server sent, parsed
	template<typename Msg>
	std::vector<Msg> SentOf(const MessageType::Game id, const bool toClientAddress = true) {
		std::vector<Msg> sent;
		for (const auto& packet : static_cast<dServerMock*>(Game::server)->GetSentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != id) continue;
			if (toClientAddress) EXPECT_EQ(packet.sysAddr, ClientAddress());
			EXPECT_FALSE(packet.broadcast);
			Msg msg;
			msg.target = target;
			EXPECT_TRUE(msg.Deserialize(bitStream));
			sent.push_back(msg);
		}
		return sent;
	}

	std::string Who(const LWOOBJID id) { return std::to_string(id); }
};

// The answer to going into or out of build mode: only the builder, naming the build area
TEST_F(BuildModeTests, TheAnswerToBuildModeNamesTheAreaAndComesOnlyToTheBuilder) {
	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	owner->SetPosition(NiPoint3(5.0f, 6.0f, 7.0f));
	GameMessages::SetBuildMode mode;
	mode.start = true;
	mode.playerId = OWNER;
	mode.distanceType = -1;
	mode.modePaused = true;
	mode.modeValue = 3;
	ClearSent();
	ASSERT_TRUE(Deliver(mode, *plaque, owner.get()));

	auto confirmed = SentOf<GameMessages::SetBuildModeConfirmed>(MessageType::Game::SET_BUILD_MODE_CONFIRMED);
	ASSERT_EQ(confirmed.size(), 1u);
	EXPECT_EQ(confirmed[0].target, PLAQUE);
	EXPECT_TRUE(confirmed[0].start);
	EXPECT_FALSE(confirmed[0].warnVisitors); // false going in
	EXPECT_TRUE(confirmed[0].modePaused);
	EXPECT_EQ(confirmed[0].modeValue, 3);
	EXPECT_EQ(confirmed[0].playerId, OWNER);
	EXPECT_EQ(confirmed[0].startPos, NiPoint3(5.0f, 6.0f, 7.0f)); // no start position: where the player stands

	ClearSent();
	mode.start = false;
	mode.startPos = NiPoint3(1.0f, 2.0f, 3.0f);
	ASSERT_TRUE(Deliver(mode, *plaque, owner.get()));
	confirmed = SentOf<GameMessages::SetBuildModeConfirmed>(MessageType::Game::SET_BUILD_MODE_CONFIRMED);
	ASSERT_EQ(confirmed.size(), 1u);
	EXPECT_FALSE(confirmed[0].start);
	EXPECT_TRUE(confirmed[0].warnVisitors); // true coming out
	EXPECT_EQ(confirmed[0].startPos, NiPoint3(1.0f, 2.0f, 3.0f)); // one that was named is kept
}

// The zone control object's script hears the mode change, naming the player, in the order things happen
TEST_F(BuildModeTests, TheZoneControlHearsEveryModeChangeInOrder) {
	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	GameMessages::SetBuildMode mode;
	mode.start = true;
	mode.playerId = OWNER;
	ASSERT_TRUE(Deliver(mode, *plaque, owner.get()));
	EXPECT_EQ(recorder.log, (std::vector<std::string>{ "OnBuildModeEnter@" + Who(OWNER) }));

	// the mode set again is heard again
	ASSERT_TRUE(Deliver(mode, *plaque, owner.get()));
	EXPECT_EQ(recorder.log.size(), 2u);

	mode.start = false;
	ASSERT_TRUE(Deliver(mode, *plaque, owner.get()));
	EXPECT_EQ(recorder.log.back(), "OnBuildModeLeave@" + Who(OWNER));
	EXPECT_EQ(recorder.log.size(), 3u);

	// a refused change is not heard
	recorder.log.clear();
	mode.start = true;
	EXPECT_FALSE(Deliver(mode, *plaque, visitor.get()));
	EXPECT_TRUE(recorder.log.empty());

	// the client's own BuildModeSet and the plaque of a build border
	GameMessages::BuildModeSet set;
	set.start = true;
	ASSERT_TRUE(Deliver(set, *owner, owner.get()));
	set.start = false;
	ASSERT_TRUE(Deliver(set, *owner, owner.get()));
	EXPECT_EQ(recorder.log, (std::vector<std::string>{ "OnBuildModeEnter@" + Who(OWNER), "OnBuildModeLeave@" + Who(OWNER) }));
}

// A trigger toggles the player's build mode: no argument flips it, enter and exit set it
TEST_F(BuildModeTests, ATriggerTogglesBuildMode) {
	auto* const triggerComponent = plaque->AddComponent<TriggerComponent>(-1, "0:0");
	auto* const trigger = triggerComponent->GetTrigger();
	trigger->enabled = true;
	LUTriggers::Command flip{ eTriggerCommandType::TOGGLE_BBB, "target", "", "" };
	LUTriggers::Command enter{ eTriggerCommandType::TOGGLE_BBB, "target", "", "enter" };
	LUTriggers::Command exit{ eTriggerCommandType::TOGGLE_BBB, "target", "", "exit" };
	LUTriggers::Event onEnter{ eTriggerEventType::ENTER, { &flip } };
	LUTriggers::Event onExit{ eTriggerEventType::EXIT, { &exit } };
	LUTriggers::Event onCustom{ eTriggerEventType::CUSTOM_EVENT, { &enter } };
	trigger->events = { &onEnter, &onExit, &onCustom };

	triggerComponent->TriggerEvent(eTriggerEventType::ENTER, owner.get());
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	triggerComponent->TriggerEvent(eTriggerEventType::ENTER, owner.get());
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
	triggerComponent->TriggerEvent(eTriggerEventType::CUSTOM_EVENT, owner.get());
	triggerComponent->TriggerEvent(eTriggerEventType::CUSTOM_EVENT, owner.get());
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*visitor));
	triggerComponent->TriggerEvent(eTriggerEventType::EXIT, owner.get());
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_EQ(recorder.log, (std::vector<std::string>{
		"OnBuildModeEnter@" + Who(OWNER), "OnBuildModeLeave@" + Who(OWNER), "OnBuildModeEnter@" + Who(OWNER),
		"OnBuildModeEnter@" + Who(OWNER), "OnBuildModeLeave@" + Who(OWNER) }));
	trigger->events.clear();
}

// A player's build mode is their own: another player's is untouched, and one that never was in it starts out of it
TEST_F(BuildModeTests, BuildModeBelongsToThePlayer) {
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
	BuildModeTestUtils::SetBuildMode(*owner, true);
	EXPECT_TRUE(BuildModeTestUtils::InBuildMode(*owner));
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*visitor));
	BuildModeTestUtils::SetBuildMode(*owner, false);
	EXPECT_FALSE(BuildModeTestUtils::InBuildMode(*owner));
}

// Picking something new while arranging is answered with a start of arranging naming the build area, from the player's
// position, with what they picked; the answer's bytes are those of the start message
TEST_F(BuildModeTests, ArrangingAgainIsAnsweredWithTheStartOfArranging) {
	ASSERT_TRUE(Deliver(GameMessages::StartBuildingWithItem{}, *plaque, owner.get()));
	owner->SetPosition(NiPoint3(5.0f, 6.0f, 7.0f));
	GameMessages::DoneArrangingWithItem pick;
	pick.newSourceBag = 1;
	pick.newSourceID = 0x1000000000000123LL;
	pick.newSourceLot = 6086;
	pick.newSourceType = 4;
	pick.newTargetID = 0x1000000000000456LL;
	pick.newTargetLot = 3315;
	pick.newTargetType = 2;
	pick.newTargetPosition = NiPoint3(8.0f, 9.0f, 10.0f);
	ClearSent();
	ASSERT_TRUE(Deliver(pick, *plaque, owner.get()));

	const auto sent = SentOf<GameMessages::StartArrangingWithItem>(MessageType::Game::START_ARRANGING_WITH_ITEM);
	ASSERT_EQ(sent.size(), 1u);
	const auto& answer = sent[0];
	EXPECT_EQ(answer.target, OWNER);
	EXPECT_FALSE(answer.firstTime);
	EXPECT_EQ(answer.buildAreaID, PLAQUE);
	EXPECT_EQ(answer.buildStartPos, NiPoint3(5.0f, 6.0f, 7.0f));
	EXPECT_EQ(answer.sourceBag, 1);
	EXPECT_EQ(answer.sourceID, 0x1000000000000123LL);
	EXPECT_EQ(answer.sourceLot, 6086);
	EXPECT_EQ(answer.sourceType, 4);
	EXPECT_EQ(answer.targetID, 0x1000000000000456LL);
	EXPECT_EQ(answer.targetLot, 3315);
	EXPECT_EQ(answer.targetType, 2);
	EXPECT_EQ(answer.targetPos, NiPoint3(8.0f, 9.0f, 10.0f));
}

// Done arranging, at the plaque or the border, hands what the player built with back to their models: their own, and
// leaving too (newSourceType 0) with no answer
TEST_F(BuildModeTests, DoneArrangingMovesTheTempModelsToTheModels) {
	constexpr LOT CAR = 8092;
	const auto componentID = 96000u + CAR;
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(CAR), componentID);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(CAR), componentID);
	CDItemComponent component{};
	component.id = componentID;
	component.stackSize = 1;
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	auto* const ownerInventory = owner->GetComponent<InventoryComponent>();
	auto* const visitorInventory = visitor->GetComponent<InventoryComponent>();
	new Item(0x7101, CAR, ownerInventory->GetInventory(eInventoryType::TEMP_MODELS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	new Item(0x7102, CAR, visitorInventory->GetInventory(eInventoryType::TEMP_MODELS), 0, 1, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);

	GameMessages::DoneArrangingWithItem leave;
	leave.newSourceType = 0;
	ClearSent();
	ASSERT_TRUE(Deliver(leave, *plaque, owner.get()));
	EXPECT_EQ(ownerInventory->GetInventory(eInventoryType::TEMP_MODELS)->GetLotCount(CAR), 0u);
	EXPECT_EQ(ownerInventory->GetInventory(eInventoryType::MODELS)->GetLotCount(CAR), 1u);
	// the other player's are theirs
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::TEMP_MODELS)->GetLotCount(CAR), 1u);
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::MODELS)->GetLotCount(CAR), 0u);
	EXPECT_TRUE(SentOf<GameMessages::StartArrangingWithItem>(MessageType::Game::START_ARRANGING_WITH_ITEM).empty());

	// and at a border
	info.lot = 9980;
	Entity border(0x0000400000000009LL, info);
	auto* const borderComponent = border.AddComponent<BuildBorderComponent>(-1);
	border.AddComponent<ModularBuildComponent>(-1);
	borderComponent->AddUser(*visitor);
	ASSERT_TRUE(Deliver(leave, border, visitor.get()));
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::TEMP_MODELS)->GetLotCount(CAR), 0u);
	EXPECT_EQ(visitorInventory->GetInventory(eInventoryType::MODELS)->GetLotCount(CAR), 1u);
}

// A border takes a player into build mode the same way, and out of it
TEST_F(BuildModeTests, TheBorderAnswersBuildModeToo) {
	info.lot = 9980;
	Entity border(0x0000400000000009LL, info);
	auto* const borderComponent = border.AddComponent<BuildBorderComponent>(-1);
	border.AddComponent<ModularBuildComponent>(-1);
	borderComponent->AddUser(*owner);
	GameMessages::SetBuildMode mode;
	mode.start = true;
	mode.playerId = OWNER;
	ClearSent();
	ASSERT_TRUE(Deliver(mode, border, owner.get()));
	const auto confirmed = SentOf<GameMessages::SetBuildModeConfirmed>(MessageType::Game::SET_BUILD_MODE_CONFIRMED);
	ASSERT_EQ(confirmed.size(), 1u);
	EXPECT_EQ(confirmed[0].target, border.GetObjectID());
	EXPECT_EQ(recorder.log, (std::vector<std::string>{ "OnBuildModeEnter@" + Who(OWNER) }));
}
