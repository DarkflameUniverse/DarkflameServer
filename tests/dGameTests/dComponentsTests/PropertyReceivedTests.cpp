#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Amf3.h"
#include "GameMessages.h"
#include "ModelComponent.h"
#include "MultiZoneEntranceComponent.h"
#include "PropertyEditorComponent.h"
#include "PropertyManagementComponent.h"
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "PropertyEntranceComponent.h"
#include "PropertyMessages.h"
#include "PropertyVendorComponent.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// A zone script that counts the property model messages it was told of
	class CountsModelMessages final : public CppScripts::Script {
	public:
		int equipped = 0;
		int rotated = 0;
		Entity* rotatedBy{};
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&CountsModelMessages::OnZonePropertyModelEquipped>();
			registrar.Register<&CountsModelMessages::OnZonePropertyModelRotated>();
		}
		void OnZonePropertyModelEquipped(Entity* self, GameMessages::ZonePropertyModelEquippedEvent& event) { ++equipped; }
		void OnZonePropertyModelRotated(Entity* self, GameMessages::ZonePropertyModelRotatedEvent& event) {
			++rotated;
			rotatedBy = event.IsFromClient() ? event.sender : Game::entityManager->GetEntity(event.msg.playerID);
		}
	};
}

// The messages a client sends about the property it stands on. Those it addresses to its player are taken by the
// player's property editor, which acts only for the player that sent them and only when that player may build here;
// those it addresses to the plaque are taken by the property.
class PropertyReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID OWNER = 0x1000000000000001LL;
	static constexpr LWOOBJID VISITOR = 0x1000000000000002LL;
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;

	std::unique_ptr<Entity> owner;
	std::unique_ptr<Entity> visitor;
	std::unique_ptr<Entity> plaque;
	PropertyManagementComponent* property{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		info.lot = 1; // a player
		owner = std::make_unique<Entity>(OWNER, info);
		owner->AddComponent<PropertyEditorComponent>(-1);
		visitor = std::make_unique<Entity>(VISITOR, info);
		visitor->AddComponent<PropertyEditorComponent>(-1);
		info.lot = 3315;
		plaque = std::make_unique<Entity>(PLAQUE, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		property->SetOwnerId(OWNER);
	}

	void TearDown() override {
		plaque.reset();
		owner.reset();
		visitor.reset();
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
};

TEST_F(PropertyReceivedTests, TheOwnerStartsAndStopsEditing) {
	EXPECT_TRUE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_EQ(property->GetBuilderCount(), 1u);
	EXPECT_TRUE(Deliver(GameMessages::PropertyEditorEnd{}, *owner, owner.get()));
	EXPECT_EQ(property->GetBuilderCount(), 0u);
}

// A player who may not build here, another player's message to the owner and an address with no player do nothing
TEST_F(PropertyReceivedTests, EditorBeginAndEndNeedTheSendingPlayerToBeAbleToBuild) {
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, nullptr));
	EXPECT_EQ(property->GetBuilderCount(), 0u);

	ASSERT_TRUE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorEnd{}, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorEnd{}, *visitor, visitor.get()));
	EXPECT_EQ(property->GetBuilderCount(), 1u);
}

TEST_F(PropertyReceivedTests, TheEditorWantsAPropertyInTheWorld) {
	plaque.reset(); // the property is gone: nothing to edit
	EXPECT_FALSE(Deliver(GameMessages::PropertyEditorBegin{}, *owner, owner.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, owner.get()));
}

TEST_F(PropertyReceivedTests, TheEditorGetsTheModelsOnThePropertyOnlyForTheBuilder) {
	property->AddModel(0x1000000000000100LL, 0x0000400000000100LL);
	auto* const server = static_cast<dServerMock*>(Game::server);
	server->ClearSentPackets();

	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, visitor.get()));
	EXPECT_TRUE(server->GetSentPackets().empty());

	EXPECT_TRUE(Deliver(GameMessages::PropertyContentsFromClient{}, *owner, owner.get()));
	EXPECT_EQ(server->GetSentPackets().size(), 1u);
}

// Placing, moving and taking models off: the player's editor takes them for the builder that sent them
TEST_F(PropertyReceivedTests, ModelMessagesAreOnlyTakenForABuilderAsTheSender) {
	GameMessages::PlacePropertyModel place;
	GameMessages::UpdateModelFromClient update;
	update.modelID = 0x1000000000000200LL;
	GameMessages::DeleteModelFromClient remove;
	remove.modelID = 0x1000000000000200LL;

	EXPECT_TRUE(Deliver(place, *owner, owner.get()));
	EXPECT_TRUE(Deliver(update, *owner, owner.get()));
	EXPECT_TRUE(Deliver(remove, *owner, owner.get()));

	for (auto* const sender : { visitor.get(), static_cast<Entity*>(nullptr) }) {
		EXPECT_FALSE(Deliver(place, *owner, sender));
		EXPECT_FALSE(Deliver(update, *owner, sender));
		EXPECT_FALSE(Deliver(remove, *owner, sender));
	}
	// a player who cannot build here is not heard for their own player either
	EXPECT_FALSE(Deliver(place, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(update, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(remove, *visitor, visitor.get()));
}

// The zone control's script hears of a builder equipping or rotating a model, only when the client sent it to the zone
// control and named itself
TEST_F(PropertyReceivedTests, ZoneControlHearsOfModelsEquippedAndRotatedByABuilder) {
	CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CountsModelMessages script;
	info.lot = 999;
	auto* const zoneControl = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	zoneControl->AddComponent<ScriptComponent>(-1)->SetScript(&script);

	GameMessages::ZonePropertyModelEquipped equipped;
	equipped.playerID = OWNER;
	GameMessages::ZonePropertyModelRotated rotated;
	rotated.playerID = OWNER;
	EXPECT_TRUE(Deliver(equipped, *zoneControl, owner.get()));
	EXPECT_TRUE(Deliver(rotated, *zoneControl, owner.get()));
	EXPECT_EQ(script.equipped, 1);
	EXPECT_EQ(script.rotated, 1);
	EXPECT_EQ(script.rotatedBy, owner.get());

	// wrong sender, a name that is not the sender's, an empty name, and a player who cannot build: nothing
	for (const auto sender : { visitor.get(), static_cast<Entity*>(nullptr) }) {
		EXPECT_FALSE(Deliver(equipped, *zoneControl, sender));
		EXPECT_FALSE(Deliver(rotated, *zoneControl, sender));
	}
	equipped.playerID = VISITOR;
	rotated.playerID = VISITOR;
	EXPECT_FALSE(Deliver(equipped, *zoneControl, visitor.get()));
	EXPECT_FALSE(Deliver(rotated, *zoneControl, visitor.get()));
	equipped.playerID = LWOOBJID_EMPTY;
	rotated.playerID = LWOOBJID_EMPTY;
	EXPECT_FALSE(Deliver(equipped, *zoneControl, owner.get()));
	EXPECT_FALSE(Deliver(rotated, *zoneControl, owner.get()));
	// to another scripted object
	equipped.playerID = OWNER;
	EXPECT_FALSE(Deliver(equipped, *owner, owner.get()));
	EXPECT_EQ(script.equipped, 1);
	EXPECT_EQ(script.rotated, 1);

	// a server-internal send is not checked
	GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelEquipped> internal;
	EXPECT_TRUE(zoneControl->HandleMsg(internal));
	EXPECT_EQ(script.equipped, 2);
}

// The behavior editor's commands are taken by the model, for a player who can build on the property whose model it is
TEST_F(PropertyReceivedTests, BehaviorCommandsNeedABuilderAndAModelOfTheProperty) {
	constexpr LWOOBJID MODEL = 0x1000000000000300LL;
	constexpr LWOOBJID STRAY = 0x1000000000000301LL;
	info.lot = 14;
	Entity model(MODEL, info);
	model.AddComponent<ModelComponent>(-1);
	Entity stray(STRAY, info);
	stray.AddComponent<ModelComponent>(-1);
	property->AddModel(MODEL, 0x0000400000000300LL);

	// (the command itself is run by the behavior editor, which needs the client's block definitions)
	const auto editor = [](Entity& target, Entity* const sender) {
		GameMessages::ControlBehaviors msg;
		msg.target = target.GetObjectID();
		msg.command = "sendBehaviorListToClient";
		msg.args = std::make_unique<AMFArrayValue>();
		GameMessages::ControlBehaviorsEvent event(std::move(msg));
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.GetComponent<ModelComponent>()->BehaviorEditor(event);
	};
	EXPECT_EQ(editor(model, owner.get()), owner.get());
	EXPECT_EQ(editor(model, visitor.get()), nullptr);
	EXPECT_EQ(editor(model, nullptr), nullptr);
	// a model that is not on the property
	EXPECT_EQ(editor(stray, owner.get()), nullptr);

	// the message is not taken for anyone else
	GameMessages::ControlBehaviors msg;
	msg.target = MODEL;
	msg.args = std::make_unique<AMFArrayValue>();
	GameMessages::ControlBehaviorsEvent event(std::move(msg));
	event.sysAddr = ClientAddress();
	event.sender = visitor.get();
	EXPECT_FALSE(model.HandleMsg(event));
	event.sender = nullptr;
	EXPECT_FALSE(model.HandleMsg(event));
}

// Who may visit and what the property is called are the owner's to set, whoever sent the message to whichever object
TEST_F(PropertyReceivedTests, OnlyTheOwnerSetsTheAccess) {
	GameMessages::SetPropertyAccess access;
	access.accessType = static_cast<uint8_t>(PropertyPrivacyOption::Public);
	EXPECT_FALSE(Deliver(access, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(access, *plaque, nullptr));
	EXPECT_EQ(property->GetPrivacyOption(), PropertyPrivacyOption::Private);
	EXPECT_TRUE(Deliver(access, *plaque, owner.get()));
	EXPECT_EQ(property->GetPrivacyOption(), PropertyPrivacyOption::Public);
}

TEST_F(PropertyReceivedTests, OnlyTheOwnerNamesTheProperty) {
	GameMessages::UpdatePropertyOrModelForFilterCheck rename;
	rename.isProperty = true;
	rename.newName = u"A Name";
	rename.newDescription = u"A description";
	// to the player (the client's own) or to the plaque
	EXPECT_TRUE(Deliver(rename, *owner, owner.get()));
	EXPECT_TRUE(Deliver(rename, *plaque, owner.get()));
	EXPECT_FALSE(Deliver(rename, *owner, visitor.get()));
	EXPECT_FALSE(Deliver(rename, *visitor, visitor.get()));
	EXPECT_FALSE(Deliver(rename, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(rename, *plaque, nullptr));
	// a model's name is not stored yet: nothing is done, nobody is told it was
	rename.isProperty = false;
	EXPECT_FALSE(Deliver(rename, *owner, owner.get()));
	EXPECT_FALSE(Deliver(rename, *plaque, owner.get()));
}

// A visitor leaves when the owner starts to build; an address with no player cannot ask
TEST_F(PropertyReceivedTests, AnyPlayerOfTheWorldMayAskToLeave) {
	EXPECT_TRUE(Deliver(GameMessages::RequestLeaveProperty{}, *plaque, visitor.get()));
	EXPECT_TRUE(Deliver(GameMessages::RequestLeaveProperty{}, *plaque, owner.get()));
	EXPECT_FALSE(Deliver(GameMessages::RequestLeaveProperty{}, *plaque, nullptr));
}

// The owner's request for the moderation status 0 again: only for their own character, status 0, on a property they may
// edit (nothing else is stored or answered)
TEST_F(PropertyReceivedTests, ModerationActionIsOnlyTakenFromABuilderForTheirOwnCharacter) {
	GameMessages::PropertyModerationAction action;
	action.characterID = OWNER;
	action.newModerationStatus = 0;
	EXPECT_TRUE(Deliver(action, *plaque, owner.get()));

	EXPECT_FALSE(Deliver(action, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(action, *plaque, nullptr));
	action.characterID = VISITOR; // the visitor naming themselves cannot build here
	EXPECT_FALSE(Deliver(action, *plaque, visitor.get()));
	action.characterID = VISITOR; // the owner naming another character
	EXPECT_FALSE(Deliver(action, *plaque, owner.get()));
	action.characterID = OWNER;
	action.newModerationStatus = 1; // any other status is a moderator's to set
	EXPECT_FALSE(Deliver(action, *plaque, owner.get()));
}

// The plaque and the guard answer a player of the world who asks for the property's data (to the address the player
// sent it from)
TEST_F(PropertyReceivedTests, AnyPlayerMayQueryThePropertyData) {
	info.lot = 9628;
	Entity guard(0x0000400000000008LL, info);
	guard.AddComponent<PropertyVendorComponent>(-1);

	for (auto* const target : { plaque.get(), &guard }) {
		EXPECT_TRUE(Deliver(GameMessages::QueryPropertyData{}, *target, visitor.get()));
		EXPECT_FALSE(Deliver(GameMessages::QueryPropertyData{}, *target, nullptr));
	}
	// an object that is neither takes none
	EXPECT_FALSE(Deliver(GameMessages::QueryPropertyData{}, *owner, owner.get()));
}

TEST_F(PropertyReceivedTests, OnlyABuilderReportsThePerformanceCost) {
	GameMessages::UpdatePropertyPerformanceCost cost;
	cost.performanceCost = 12.5f;
	EXPECT_TRUE(Deliver(cost, *plaque, owner.get()));
	EXPECT_FALSE(Deliver(cost, *plaque, visitor.get()));
	EXPECT_FALSE(Deliver(cost, *plaque, nullptr));
	cost.performanceCost = 0.0f; // nothing to store
	EXPECT_TRUE(Deliver(cost, *plaque, owner.get()));
	EXPECT_FALSE(Deliver(cost, *plaque, visitor.get()));
}

// An entrance lists properties for and sends away only a player it showed its menu to
TEST_F(PropertyReceivedTests, AnEntranceTakesBrowsingAndChoiceOnlyFromAPlayerWhoUsedIt) {
	info.lot = 14224;
	Entity entrance(0x0000400000000009LL, info);
	auto* const component = entrance.AddComponent<PropertyEntranceComponent>(-1);

	GameMessages::PropertyEntranceSync sync;
	GameMessages::EnterProperty1 enter;
	EXPECT_FALSE(Deliver(sync, entrance, owner.get()));
	EXPECT_FALSE(Deliver(enter, entrance, owner.get()));

	component->ShowMenuTo(*owner);
	EXPECT_TRUE(Deliver(sync, entrance, owner.get()));
	EXPECT_TRUE(Deliver(enter, entrance, owner.get()));
	// another player, and an address with no player
	EXPECT_FALSE(Deliver(sync, entrance, visitor.get()));
	EXPECT_FALSE(Deliver(enter, entrance, visitor.get()));
	EXPECT_FALSE(Deliver(sync, entrance, nullptr));
	EXPECT_FALSE(Deliver(enter, entrance, nullptr));
	// an object that is not an entrance
	EXPECT_FALSE(Deliver(sync, *plaque, owner.get()));
}

TEST_F(PropertyReceivedTests, AWorldEntranceTakesTheChoiceOnlyFromAPlayerWhoUsedIt) {
	info.lot = 14224;
	Entity entrance(0x0000400000000010LL, info);
	auto* const component = entrance.AddComponent<MultiZoneEntranceComponent>(-1);

	GameMessages::EnterProperty1 enter;
	enter.index = 0;
	EXPECT_FALSE(Deliver(enter, entrance, owner.get()));
	component->ShowMenuTo(*owner);
	EXPECT_TRUE(Deliver(enter, entrance, owner.get()));
	EXPECT_FALSE(Deliver(enter, entrance, visitor.get()));
	EXPECT_FALSE(Deliver(enter, entrance, nullptr));
}

// The server places models where the client lets them be: inside the plot's path, or anywhere on an entire-zone
// property (size code 1). A Headspace (type 3) is bounded by its row's path like any other property.
TEST_F(PropertyReceivedTests, BuildBoundsFollowTheSizeCode) {
	CDClientDatabase::ExecuteDML("INSERT INTO PropertyTemplate (id, mapID, path) VALUES (25302, 1, '10 0 10 -10 0 10 -10 0 -10 10 0 -10');");
	auto& templates = CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>();
	CDPropertyTemplate row{};
	row.id = 25302;
	row.mapID = 1;
	row.maxBuildHeight = 16.0f;
	row.sizecode = 2;
	templates.push_back(row);

	const NiPoint3 inside{ 0.0f, 1.0f, 0.0f };
	const NiPoint3 farAway{ 500.0f, 1.0f, 500.0f };
	const NiPoint3 high{ 0.0f, 100.0f, 0.0f };
	EXPECT_TRUE(property->IsInsidePlot(inside));
	EXPECT_FALSE(property->IsInsidePlot(farAway));
	EXPECT_FALSE(property->IsInsidePlot(high));

	templates.back().type = 3;
	EXPECT_TRUE(property->IsInsidePlot(inside));
	EXPECT_FALSE(property->IsInsidePlot(farAway));
	EXPECT_FALSE(property->IsInsidePlot(high));

	templates.back().sizecode = 1;
	EXPECT_TRUE(property->IsInsidePlot(inside));
	EXPECT_TRUE(property->IsInsidePlot(farAway));
	EXPECT_TRUE(property->IsInsidePlot(high));
	templates.clear();
}
