// A player's brick by brick building session, as the messages a client sends reach it (docs/BuildWorkflow.md): opening a
// model, the quick save, saving, putting a model back, leaving brick mode and the recovery of a build that ended without a
// save. Pinned on what reaches the database (the UGC rows and the autosave), the player's inventories and what is sent.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BBBComponent.h"
#include "BrickByBrick.h"
#include "BuildingMessages.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ClientPackets.h"
#include "Database.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Inventory.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "Sd0.h"
#include "User.h"
#include "ZoneMessages.h"
#include "dZoneManager.h"
#include "Spawner.h"
#include "eBlueprintSaveResponseType.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"
#include "tinyxml2.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <map>
#include <set>
#include <tuple>
#include <sstream>

using namespace GameMessageTestUtils;

namespace {
	struct UgcRow {
		std::string sd0;
		uint64_t blueprintId{};
		uint32_t accountId{};
		LWOOBJID characterId{};
		int64_t processAfter{};
		std::optional<LWOOBJID> unsplitId;
	};

	struct UnsplitRow {
		std::string sd0;
		LWOOBJID id{};
		uint32_t accountId{};
		LWOOBJID characterId{};
	};

	// Keeps the UGC rows a session writes, and hands out real persistent ids
	class BbbDatabase : public TestSQLDatabase {
	public:
		std::vector<UgcRow> ugc;
		std::vector<UnsplitRow> unsplit;
	
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ "<obj v=\"1\"><char cc=\"0\"/></obj>", 1 }; }
		bool SaveCharacterXml(const LWOOBJID, const std::string_view, const uint64_t) override { return true; }
		IObjectIdTracker::Range GetPersistentIdRange() override { return { 0x10000, 0x7FFFFFFF }; }

		void InsertNewUgcModel(std::stringstream& sd0Data, const uint64_t blueprintId, const uint32_t accountId, const LWOOBJID characterId, const int64_t processAfter, const std::optional<LWOOBJID> unsplitId) override {
			ugc.push_back({ sd0Data.str(), blueprintId, accountId, characterId, processAfter, unsplitId });
		}
		void InsertUnsplitUgcModel(std::stringstream& sd0Data, const LWOOBJID id, const uint32_t accountId, const LWOOBJID characterId) override {
			unsplit.push_back({ sd0Data.str(), id, accountId, characterId });
		}
		std::optional<IUgc::Model> GetUgcModel(const LWOOBJID ugcId) override {
			for (const auto& row : ugc) {
				if (static_cast<LWOOBJID>(row.blueprintId) != ugcId) continue;
				IUgc::Model model;
				model.id = ugcId;
				model.lxfmlData.str(row.sd0);
				return model;
			}
			return std::nullopt;
		}
	};

	// Two bricks far apart: two separate models in one build
	constexpr const char* TWO_MODELS = R"(<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<LXFML versionMajor="5" versionMinor="0">
	<Meta><Application name="LEGO Universe" versionMajor="0" versionMinor="0"/><Brand name="LEGOUniverse"/><BrickSet version="457"/></Meta>
	<Bricks>
		<Brick refID="0" designID="3001"><Part refID="0" designID="3001" materials="23"><Bone refID="0" transformation="1,0,0,0,1,0,0,0,1,0,0,0"/></Part></Brick>
		<Brick refID="1" designID="3001"><Part refID="1" designID="3001" materials="23"><Bone refID="1" transformation="1,0,0,0,1,0,0,0,1,100,0,0"/></Part></Brick>
	</Bricks>
	<RigidSystems>
		<RigidSystem><Rigid refID="0" transformation="1,0,0,0,1,0,0,0,1,0,0,0" boneRefs="0"/></RigidSystem>
		<RigidSystem><Rigid refID="1" transformation="1,0,0,0,1,0,0,0,1,100,0,0" boneRefs="1"/></RigidSystem>
	</RigidSystems>
	<GroupSystems><GroupSystem/></GroupSystems>
</LXFML>)";

	// The sd0 a client sends: the header, then the compressed chunks
	std::string ToSd0(const std::string& lxfml) {
		Sd0 sd0;
		sd0.FromData(reinterpret_cast<const uint8_t*>(lxfml.data()), lxfml.size());
		std::string data;
		for (const auto& chunk : sd0.GetAsVector()) data.append(reinterpret_cast<const char*>(chunk.data()), chunk.size());
		return data;
	}

	const std::string HEADER_ONLY("sd0\x01\xff", 5);
	// A chunk that is not zlib: no LXFML can be read from it
	const std::string UNREADABLE("sd0\x01\xff\x04\x00\x00\x00\x01\x02\x03\x04", 13);
}

class BBBSessionTests : public GameDependenciesTest {
protected:
	static constexpr LOT BRICK = 3001;
	static constexpr LOT OTHER_BRICK = 3002;
	static constexpr LOT HAT = 1003;
	static constexpr LOT PREMADE = 7000;
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;

	BbbDatabase* db{};
	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<User> otherUser;
	std::unique_ptr<Character> otherCharacter;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> plaque;
	// An object every client message can be addressed to (initialized: it hears the messages of any object)
	std::unique_ptr<Entity> anyObject;
	PropertyManagementComponent* property{};
	InventoryComponent* inventory{};
	LWOOBJID nextId = 0x1000000000007000LL;

	void SetUp() override {
		SetUpDependencies();
		db = new BbbDatabase();
		Database::_setDatabase(db);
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
		CDClientDatabase::ExecuteDML("CREATE TABLE BrickIDTable (NDObjectID INTEGER, LEGOBrickID INTEGER);");
		RegisterLot(BrickByBrick::MODEL_ITEM_LOT, 1);
		RegisterLot(PREMADE, 1);
		RegisterLot(BRICK, 999);
		RegisterLot(OTHER_BRICK, 999);
		RegisterLot(HAT, 1);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(1, 0);

		// The zone control the property's models are spawned under
		info.lot = 2365;
		Game::zoneManager->_setZoneControlObject(Game::entityManager->CreateEntity(info, nullptr, nullptr, true));

		player = MakePlayer(user, character, 1);
		inventory = player->GetComponent<InventoryComponent>();
		other = MakePlayer(otherUser, otherCharacter, 2);

		info.lot = 3315;
		plaque = std::make_unique<Entity>(PLAQUE, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		property->SetOwnerId(player->GetObjectID());
		info.lot = 999;
		anyObject = std::make_unique<Entity>(0x0000400000000501LL, info);
		anyObject->Initialize();
		ClearSent();
	}

	void TearDown() override {
		Game::zoneManager->_setZoneControlObject(nullptr);
		plaque.reset();
		anyObject.reset();
		for (auto* const p : { &player, &other }) {
			Game::entityManager->_removeEntity((*p)->GetObjectID());
			(*p)->SetCharacter(nullptr);
			p->reset();
		}
		character.reset();
		otherCharacter.reset();
		user.reset();
		otherUser.reset();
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

	std::unique_ptr<Entity> MakePlayer(std::unique_ptr<User>& u, std::unique_ptr<Character>& c, const LWOOBJID characterId) {
		info.lot = 1;
		u = std::make_unique<User>(ClientAddress(), "player", "key");
		c = std::make_unique<Character>(characterId, u.get());
		c->UpdateFromDatabase();
		auto entity = std::make_unique<Entity>(c->GetObjectID(), info);
		entity->AddComponent<InventoryComponent>(-1);
		entity->AddComponent<BBBComponent>(0);
		entity->SetCharacter(c.get());
		c->SetEntity(entity.get());
		entity->AddComponent<CharacterComponent>(-1, c.get(), ClientAddress())->InitializeStatisticsFromString("");
		Game::entityManager->_addEntity(entity.get());
		return entity;
	}

	// A brick built model item in `type`: its UGID is the subkey, its blueprint in the config
	Item* GiveModel(const eInventoryType type, const LWOOBJID blueprintId = 0x1000000000000100LL) {
		const auto id = nextId++;
		const auto ugId = nextId++;
		const auto slot = static_cast<uint32_t>(inventory->GetInventory(type)->GetItems().size());
		return new Item(id, BrickByBrick::MODEL_ITEM_LOT, inventory->GetInventory(type), slot, 1, false,
			BrickByBrick::ModelItemConfig(blueprintId, ugId, "10447,0,0,0,0"), LWOOBJID_EMPTY, ugId, eLootSourceType::NONE);
	}

	Item* Give(const LOT lot, const uint32_t count, const eInventoryType type) {
		const auto slot = static_cast<uint32_t>(inventory->GetInventory(type)->GetItems().size());
		return new Item(nextId++, lot, inventory->GetInventory(type), slot, count, false, {}, LWOOBJID_EMPTY, LWOOBJID_EMPTY, eLootSourceType::NONE);
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	bool LeaveBrickMode() {
		GameMessages::ActivateBrickMode leave;
		leave.enterFlag = false;
		return Deliver(leave, *player, player.get());
	}

	const std::vector<CapturedPacket>& SentPackets() { return static_cast<dServerMock*>(Game::server)->GetSentPackets(); }
	void ClearSent() { static_cast<dServerMock*>(Game::server)->ClearSentPackets(); }

	// What each sent packet is: "game:<id>" for a game message, "client:<id>" for another client packet
	std::vector<std::string> SentKinds() {
		std::vector<std::string> kinds;
		for (const auto& packet : SentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LUBitStream header;
			if (!header.ReadHeader(bitStream)) { kinds.push_back("?"); continue; }
			if (header.internalPacketID == static_cast<uint32_t>(MessageType::Client::GAME_MSG)) {
				LWOOBJID target{};
				uint16_t msgId{};
				bitStream.Read(target);
				bitStream.Read(msgId);
				kinds.push_back("game:" + std::to_string(msgId));
			} else {
				kinds.push_back("client:" + std::to_string(header.internalPacketID));
			}
		}
		return kinds;
	}

	static std::string GameKind(const MessageType::Game id) { return "game:" + std::to_string(static_cast<uint16_t>(id)); }
	static std::string ClientKind(const MessageType::Client id) { return "client:" + std::to_string(static_cast<uint32_t>(id)); }

	// Every sent client packet of this type, read back
	template<typename Packet>
	std::vector<Packet> SentClient() {
		std::vector<Packet> found;
		const Packet kind;
		for (const auto& packet : SentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			Packet read;
			if (!read.ReadHeader(bitStream) || read.internalPacketID != kind.internalPacketID) continue;
			EXPECT_TRUE(read.Deserialize(bitStream));
			found.push_back(read);
		}
		return found;
	}

	// Every sent game message of this type, read back
	template<typename Msg>
	std::vector<Msg> SentGame() {
		std::vector<Msg> found;
		const Msg kind;
		for (const auto& packet : SentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != kind.msgId) continue;
			Msg read;
			read.target = target;
			EXPECT_TRUE(read.Deserialize(bitStream));
			found.push_back(read);
		}
		return found;
	}

	std::vector<LWOOBJID> Ids(const eInventoryType type) {
		std::vector<LWOOBJID> ids;
		for (const auto& [id, item] : inventory->GetInventory(type)->GetItems()) ids.push_back(id);
		std::sort(ids.begin(), ids.end());
		return ids;
	}

	uint32_t Count(const eInventoryType type, const LOT lot) { return inventory->GetInventory(type)->GetLotCount(lot); }
	eInventoryType BagOf(const LWOOBJID id) {
		auto* const item = inventory->FindItemById(id);
		return item ? item->GetInventory()->GetType() : eInventoryType::INVALID;
	}

	// The models placed on the property: each spawned object with its UGID (the spawner id), blueprint and place
	struct Placed {
		LOT lot{};
		LWOOBJID modelId{};
		LWOOBJID userModelId{};
		LWOOBJID blueprintId{};
		NiPoint3 position{};
	};
	std::vector<Placed> PlacedModels() {
		std::vector<Placed> placed;
		for (const auto& [objectId, modelId] : property->GetModels()) {
			auto* const model = Game::entityManager->GetEntity(objectId);
			if (!model) continue;
			placed.push_back({ model->GetLOT(), modelId, model->GetVar<LWOOBJID>(u"userModelID"), model->GetVar<LWOOBJID>(u"blueprintid"),
				model->GetSpawner() && !model->GetSpawner()->m_Info.nodes.empty() ? model->GetSpawner()->m_Info.nodes[0]->position : NiPoint3Constant::ZERO });
		}
		return placed;
	}

	static std::string Text(const LwoNameValue& config, const std::u16string& key) {
		const auto it = config.find(key);
		return it == config.end() || !it->second ? "<missing>" : it->second->GetValueAsString();
	}
};

// ---- Opening a model (BBBLoadItemRequest) ----

// A model from MODELS moves into MODELS_IN_BBB keeping its id, subkey and config, and the answer names it twice
TEST_F(BBBSessionTests, OpeningAModelMovesItIntoTheBuildKeepingItsId) {
	auto* const model = GiveModel(eInventoryType::MODELS);
	const auto id = model->GetId();
	const auto ugId = model->GetSubKey();

	GameMessages::BBBLoadItemRequest load;
	load.itemID = id;
	EXPECT_TRUE(Deliver(load, *player, player.get()));

	EXPECT_EQ(BagOf(id), eInventoryType::MODELS_IN_BBB);
	auto* const moved = inventory->FindItemById(id);
	ASSERT_NE(moved, nullptr);
	EXPECT_EQ(moved->GetSubKey(), ugId);
	EXPECT_EQ(BrickByBrick::ConfigObjectId(moved->GetConfig(), u"blueprintid"), 0x1000000000000100LL);
	EXPECT_EQ(Text(moved->GetConfig(), u"userModelBehaviors"), "10447,0,0,0,0");

	const auto answers = SentClient<ClientPackets::BlueprintLoadItemResponse>();
	ASSERT_EQ(answers.size(), 1u);
	EXPECT_EQ(answers[0].success, 1);
	EXPECT_EQ(answers[0].itemId, id);
	EXPECT_EQ(answers[0].destItemId, id);
	// the answer comes after the inventory moves
	EXPECT_EQ(SentKinds().back(), ClientKind(MessageType::Client::BLUEPRINT_LOAD_RESPONSE_ITEMID));

	// opened again: already there, the same answer and no move
	ClearSent();
	EXPECT_TRUE(Deliver(load, *player, player.get()));
	ASSERT_EQ(SentPackets().size(), 1u);
	EXPECT_EQ(SentClient<ClientPackets::BlueprintLoadItemResponse>()[0].success, 1);
}

// No such model, or an item from another bag: refused with the same id, nothing moves
TEST_F(BBBSessionTests, OpeningSomethingThatIsNotAModelIsRefused) {
	auto* const hat = Give(HAT, 1, eInventoryType::ITEMS);
	for (const auto id : { LWOOBJID{ 0x1000000000009999LL }, hat->GetId() }) {
		ClearSent();
		GameMessages::BBBLoadItemRequest load;
		load.itemID = id;
		EXPECT_TRUE(Deliver(load, *player, player.get()));
		const auto answers = SentClient<ClientPackets::BlueprintLoadItemResponse>();
		ASSERT_EQ(answers.size(), 1u);
		EXPECT_EQ(answers[0].success, 0);
		EXPECT_EQ(answers[0].itemId, id);
		EXPECT_EQ(answers[0].destItemId, id);
		EXPECT_EQ(SentPackets().size(), 1u);
	}
	EXPECT_EQ(BagOf(hat->GetId()), eInventoryType::ITEMS);
	EXPECT_TRUE(Ids(eInventoryType::MODELS_IN_BBB).empty());
}

// Only the player itself is heard, from its own client
TEST_F(BBBSessionTests, OnlyThePlayersOwnClientOpensItsModels) {
	auto* const model = GiveModel(eInventoryType::MODELS);
	GameMessages::BBBLoadItemRequest load;
	load.itemID = model->GetId();
	EXPECT_FALSE(Deliver(load, *player, other.get()));
	EXPECT_FALSE(Deliver(load, *player, nullptr));
	EXPECT_EQ(BagOf(model->GetId()), eInventoryType::MODELS);
	EXPECT_TRUE(SentPackets().empty());
}

// ---- The quick save (SetBBBAutosave) ----

// The quick save keeps the build and the models open at that moment; the bare header clears it; nothing is sent
TEST_F(BBBSessionTests, TheQuickSaveKeepsTheBuildAndTheOpenModels) {
	auto* const a = GiveModel(eInventoryType::MODELS_IN_BBB);
	auto* const b = GiveModel(eInventoryType::MODELS_IN_BBB);
	GiveModel(eInventoryType::MODELS);
	const auto sd0 = ToSd0(TWO_MODELS);

	GameMessages::SetBBBAutosave autosave;
	autosave.lxfmlDataCompressed = sd0;
	EXPECT_TRUE(Deliver(autosave, *player, player.get()));
	const auto saved = Database::Get()->GetBbbAutosave(player->GetObjectID());
	ASSERT_TRUE(saved.has_value());
	EXPECT_EQ(saved->lxfml, sd0);
	auto sources = saved->sourceItems;
	std::sort(sources.begin(), sources.end());
	EXPECT_EQ(sources, (std::vector<LWOOBJID>{ a->GetId(), b->GetId() }));
	EXPECT_EQ(saved->heldAt, 0);
	EXPECT_GT(saved->updatedAt, 0);
	EXPECT_TRUE(SentPackets().empty());

	// another player's quick save is not this one's
	EXPECT_FALSE(Deliver(autosave, *player, other.get()));
	EXPECT_FALSE(Database::Get()->GetBbbAutosave(other->GetObjectID()).has_value());

	autosave.lxfmlDataCompressed = HEADER_ONLY;
	EXPECT_TRUE(Deliver(autosave, *player, player.get()));
	EXPECT_FALSE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	// the models stay open
	EXPECT_EQ(Ids(eInventoryType::MODELS_IN_BBB).size(), 2u);
}

// ---- Saving (BBBSaveRequest) ----

// A save on the player's property: the build is kept whole (the unsplit row), every model it splits into is a new UGC
// row pointing to it, the models are placed, the opened models are used up, the bricks go back, the autosave is gone
TEST_F(BBBSessionTests, ASaveStoresEveryModelAndPlacesIt) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	const auto openedId = opened->GetId();
	auto* const kept = GiveModel(eInventoryType::MODELS);
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Give(BRICK, 6, eInventoryType::BRICKS);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { openedId }, 1, 0 });
	const auto sd0 = ToSd0(TWO_MODELS);

	GameMessages::BBBSaveRequest save;
	save.localID = 0x55;
	save.lxfmlDataCompressed = sd0;
	EXPECT_TRUE(Deliver(save, *player, player.get()));

	// the database: the build as sent, then one row per model
	ASSERT_EQ(db->unsplit.size(), 1u);
	EXPECT_EQ(db->unsplit[0].sd0, sd0);
	EXPECT_EQ(db->unsplit[0].accountId, user->GetAccountID());
	EXPECT_EQ(db->unsplit[0].characterId, character->GetID());
	ASSERT_EQ(db->ugc.size(), 2u);
	std::set<uint64_t> blueprints;
	for (const auto& row : db->ugc) {
		EXPECT_EQ(row.accountId, user->GetAccountID());
		EXPECT_EQ(row.characterId, character->GetID());
		ASSERT_TRUE(row.unsplitId.has_value());
		EXPECT_EQ(*row.unsplitId, db->unsplit[0].id);
		EXPECT_GT(row.processAfter, 0);
		std::istringstream stream(row.sd0);
		Sd0 model(stream);
		EXPECT_NE(model.GetAsStringUncompressed().find("<LXFML"), std::string::npos);
		blueprints.insert(row.blueprintId);
	}
	EXPECT_EQ(blueprints.size(), 2u);

	// the answer: every model's blueprint and its own sd0, as stored
	const auto answers = SentClient<ClientPackets::BlueprintSaveResponse>();
	ASSERT_EQ(answers.size(), 1u);
	EXPECT_EQ(answers[0].localId, 0x55);
	EXPECT_EQ(answers[0].reasonCode, eBlueprintSaveResponseType::EverythingWorked);
	ASSERT_EQ(answers[0].models.size(), 2u);
	for (size_t i = 0; i < 2; i++) {
		EXPECT_EQ(static_cast<uint64_t>(answers[0].models[i].blueprintId), db->ugc[i].blueprintId);
		std::istringstream sent(answers[0].models[i].data);
		std::istringstream stored(db->ugc[i].sd0);
		EXPECT_EQ(Sd0(sent).GetAsStringUncompressed(), Sd0(stored).GetAsStringUncompressed());
	}

	// the inventories: the opened model is used up, the other model stays, the bricks are back (not used up)
	EXPECT_TRUE(Ids(eInventoryType::MODELS_IN_BBB).empty());
	EXPECT_EQ(inventory->FindItemById(openedId), nullptr);
	EXPECT_EQ(BagOf(kept->GetId()), eInventoryType::MODELS);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 0u);
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 10u);
	EXPECT_FALSE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());

	// the property: each model placed with its blueprint and a UGID of its own
	const auto models = PlacedModels();
	ASSERT_EQ(models.size(), 2u);
	std::set<uint64_t> placed;
	std::set<LWOOBJID> ugIds;
	for (const auto& model : models) {
		EXPECT_EQ(model.lot, BrickByBrick::MODEL_OBJECT_LOT);
		EXPECT_EQ(model.userModelId, model.modelId);
		ugIds.insert(model.modelId);
		placed.insert(model.blueprintId);
	}
	EXPECT_EQ(placed, blueprints);
	EXPECT_EQ(ugIds.size(), 2u);

	// the order: the bricks first, the answer, the opened model gone, then the client is told to look at the property again
	const auto kinds = SentKinds();
	const auto answer = std::find(kinds.begin(), kinds.end(), ClientKind(MessageType::Client::BLUEPRINT_SAVE_RESPONSE));
	ASSERT_NE(answer, kinds.end());
	EXPECT_NE(std::find(kinds.begin(), answer, GameKind(MessageType::Game::ADD_ITEM_TO_INVENTORY_CLIENT_SYNC)), answer);
	EXPECT_NE(std::find(answer, kinds.end(), GameKind(MessageType::Game::REMOVE_ITEM_FROM_INVENTORY)), kinds.end());
	EXPECT_EQ(kinds.back(), GameKind(MessageType::Game::REQUERY_PROPERTY_MODELS));
	EXPECT_EQ(SentGame<GameMessages::RequeryPropertyModels>().size(), 1u);
}

// With bbb_consume_bricks the bricks a saved build used are gone
TEST_F(BBBSessionTests, ASaveUsesUpTheBricksWhenConfigured) {
	Game::config->SetDatabaseValues({ { "bbb_consume_bricks", "1" } }, {});
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Give(BRICK, 6, eInventoryType::BRICKS);
	GameMessages::BBBSaveRequest save;
	save.lxfmlDataCompressed = ToSd0(TWO_MODELS);
	EXPECT_TRUE(Deliver(save, *player, player.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 0u);
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 6u);
}

// Someone who may not build here: PlacementFailed, nothing stored, nothing moves
TEST_F(BBBSessionTests, ASaveWhereThePlayerCannotBuildChangesNothing) {
	property->SetOwnerId(other->GetObjectID());
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { opened->GetId() }, 1, 0 });

	GameMessages::BBBSaveRequest save;
	save.localID = 3;
	save.lxfmlDataCompressed = ToSd0(TWO_MODELS);
	EXPECT_TRUE(Deliver(save, *player, player.get()));

	ASSERT_EQ(SentPackets().size(), 1u);
	const auto answers = SentClient<ClientPackets::BlueprintSaveResponse>();
	ASSERT_EQ(answers.size(), 1u);
	EXPECT_EQ(answers[0].localId, 3);
	EXPECT_EQ(answers[0].reasonCode, eBlueprintSaveResponseType::PlacementFailed);
	EXPECT_TRUE(answers[0].models.empty());
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_TRUE(db->unsplit.empty());
	EXPECT_EQ(BagOf(opened->GetId()), eInventoryType::MODELS_IN_BBB);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 4u);
	EXPECT_TRUE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
}

// A build that can't be read: ModelGenerationFailed, the client keeps the build, nothing stored or moved
TEST_F(BBBSessionTests, ABuildThatCannotBeReadIsNotStored) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { opened->GetId() }, 1, 0 });

	for (const auto& data : { UNREADABLE, HEADER_ONLY, ToSd0("<LXFML><Bricks/></LXFML>") }) {
		ClearSent();
		GameMessages::BBBSaveRequest save;
		save.localID = 9;
		save.lxfmlDataCompressed = data;
		EXPECT_TRUE(Deliver(save, *player, player.get()));
		ASSERT_EQ(SentPackets().size(), 1u);
		const auto answers = SentClient<ClientPackets::BlueprintSaveResponse>();
		ASSERT_EQ(answers.size(), 1u);
		EXPECT_EQ(answers[0].localId, 9);
		EXPECT_EQ(answers[0].reasonCode, eBlueprintSaveResponseType::ModelGenerationFailed);
	}
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_EQ(BagOf(opened->GetId()), eInventoryType::MODELS_IN_BBB);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 4u);
	EXPECT_TRUE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	EXPECT_TRUE(PlacedModels().empty());
}

// ---- Putting a model back (UnUseBBBModel) ----

// Without a world transform the model goes back to MODELS with its id, and the autosave no longer uses it up; nothing
// is sent but the move
TEST_F(BBBSessionTests, AModelPutBackGoesToModelsAndLeavesTheAutosave) {
	auto* const a = GiveModel(eInventoryType::MODELS_IN_BBB);
	auto* const b = GiveModel(eInventoryType::MODELS_IN_BBB);
	const auto aId = a->GetId();
	const auto bId = b->GetId();
	const auto aUgId = a->GetSubKey();
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { aId, bId }, 1, 0 });

	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = aId;
	EXPECT_TRUE(Deliver(unUse, *anyObject, player.get()));

	EXPECT_EQ(BagOf(aId), eInventoryType::MODELS);
	EXPECT_EQ(inventory->FindItemById(aId)->GetSubKey(), aUgId);
	EXPECT_EQ(BagOf(bId), eInventoryType::MODELS_IN_BBB);
	EXPECT_EQ(Database::Get()->GetBbbAutosave(player->GetObjectID())->sourceItems, (std::vector<LWOOBJID>{ bId }));
	EXPECT_TRUE(SentClient<ClientPackets::BlueprintSaveResponse>().empty());
}

// With a world transform, on the player's property: placed back there (the item is used up, the model keeps its UGID),
// and the client's saving state ends with PlacementFailed for local id 0, which keeps the build
TEST_F(BBBSessionTests, AModelPutBackWithATransformIsPlacedOnTheProperty) {
	auto* const model = GiveModel(eInventoryType::MODELS_IN_BBB, 0x1000000000000222LL);
	const auto id = model->GetId();
	const auto ugId = model->GetSubKey();

	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = id;
	unUse.bHasWorldTransform = true;
	unUse.worldPos = NiPoint3(10.0f, 20.0f, 30.0f);
	EXPECT_TRUE(Deliver(unUse, *anyObject, player.get()));

	EXPECT_EQ(inventory->FindItemById(id), nullptr);
	const auto models = PlacedModels();
	ASSERT_EQ(models.size(), 1u);
	EXPECT_EQ(models[0].modelId, ugId);
	EXPECT_EQ(models[0].lot, BrickByBrick::MODEL_OBJECT_LOT);
	EXPECT_EQ(models[0].blueprintId, 0x1000000000000222LL);
	EXPECT_EQ(models[0].position, NiPoint3(10.0f, 20.0f, 30.0f));

	const auto answers = SentClient<ClientPackets::BlueprintSaveResponse>();
	ASSERT_EQ(answers.size(), 1u);
	EXPECT_EQ(answers[0].localId, LWOOBJID_EMPTY);
	EXPECT_EQ(answers[0].reasonCode, eBlueprintSaveResponseType::PlacementFailed);
	EXPECT_EQ(SentKinds().back(), ClientKind(MessageType::Client::BLUEPRINT_SAVE_RESPONSE));
}

// With a world transform where the player can't build: back to MODELS, and the saving state still ends
TEST_F(BBBSessionTests, AModelPutBackWhereThePlayerCannotBuildGoesToModels) {
	property->SetOwnerId(other->GetObjectID());
	auto* const model = GiveModel(eInventoryType::MODELS_IN_BBB);
	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = model->GetId();
	unUse.bHasWorldTransform = true;
	EXPECT_TRUE(Deliver(unUse, *anyObject, player.get()));
	EXPECT_EQ(BagOf(unUse.modelID), eInventoryType::MODELS);
	EXPECT_TRUE(PlacedModels().empty());
	EXPECT_EQ(SentClient<ClientPackets::BlueprintSaveResponse>().size(), 1u);
}

// A model that is not open stays where it is; the autosave still forgets it, and the saving state still ends
TEST_F(BBBSessionTests, PuttingBackAModelThatIsNotOpenMovesNothing) {
	auto* const model = GiveModel(eInventoryType::MODELS);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { model->GetId(), 5 }, 1, 0 });
	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = model->GetId();
	unUse.bHasWorldTransform = true;
	EXPECT_TRUE(Deliver(unUse, *anyObject, player.get()));
	EXPECT_EQ(BagOf(model->GetId()), eInventoryType::MODELS);
	EXPECT_EQ(Database::Get()->GetBbbAutosave(player->GetObjectID())->sourceItems, (std::vector<LWOOBJID>{ 5 }));
	ASSERT_EQ(SentPackets().size(), 1u);
	EXPECT_EQ(SentClient<ClientPackets::BlueprintSaveResponse>().size(), 1u);
}

// Addressed to any object, it acts for the player that sent it
TEST_F(BBBSessionTests, PuttingBackActsForTheSenderWhateverItIsAddressedTo) {
	auto* const model = GiveModel(eInventoryType::MODELS_IN_BBB);
	GameMessages::UnUseBBBModel unUse;
	unUse.modelID = model->GetId();
	// from nobody: nothing; from another player: that player's own (it has no such model)
	EXPECT_FALSE(Deliver(unUse, *anyObject, nullptr));
	EXPECT_TRUE(Deliver(unUse, *anyObject, other.get()));
	EXPECT_EQ(BagOf(model->GetId()), eInventoryType::MODELS_IN_BBB);
	// from the player, addressed to another object or to the player
	EXPECT_TRUE(Deliver(unUse, *anyObject, player.get()));
	EXPECT_EQ(BagOf(model->GetId()), eInventoryType::MODELS);
}

// ---- Bricks (MoveInventoryBatch) ----

// Between BRICKS and BRICKS_IN_BBB, both ways; all or nothing unless partial is allowed; nothing else moves
TEST_F(BBBSessionTests, BricksMoveBetweenTheBrickBagsOnly) {
	Give(BRICK, 5, eInventoryType::BRICKS);
	Give(OTHER_BRICK, 2, eInventoryType::BRICKS);
	GameMessages::MoveInventoryBatch move;
	move.srcBag = eInventoryType::BRICKS;
	move.dstBag = eInventoryType::BRICKS_IN_BBB;
	move.moveLOT = BRICK;
	move.count = 3;
	EXPECT_TRUE(Deliver(move, *player, player.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 2u);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 3u);
	EXPECT_EQ(Count(eInventoryType::BRICKS, OTHER_BRICK), 2u);
	const auto adds = SentGame<GameMessages::AddItemToInventoryClientSync>();
	ASSERT_EQ(adds.size(), 1u);
	EXPECT_EQ(adds[0].invType, eInventoryType::BRICKS_IN_BBB);

	// more than there is, not partial: nothing
	ClearSent();
	move.count = 3;
	EXPECT_TRUE(Deliver(move, *player, player.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 2u);
	EXPECT_TRUE(SentPackets().empty());

	// partial: what there is
	move.bAllowPartial = true;
	EXPECT_TRUE(Deliver(move, *player, player.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 0u);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 5u);

	// back
	GameMessages::MoveInventoryBatch back;
	back.srcBag = eInventoryType::BRICKS_IN_BBB;
	back.dstBag = eInventoryType::BRICKS;
	back.moveLOT = BRICK;
	back.count = 4;
	EXPECT_TRUE(Deliver(back, *player, player.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 4u);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 1u);

	// any other bag, the same bag, no LOT or no count: ignored
	auto* const hat = Give(HAT, 1, eInventoryType::ITEMS);
	ClearSent();
	for (const auto& [src, dst, lot, count] : std::vector<std::tuple<eInventoryType, eInventoryType, LOT, uint32_t>>{
		{ eInventoryType::ITEMS, eInventoryType::BRICKS_IN_BBB, HAT, 1 },
		{ eInventoryType::BRICKS, eInventoryType::MODELS, BRICK, 1 },
		{ eInventoryType::BRICKS_IN_BBB, eInventoryType::BRICKS_IN_BBB, BRICK, 1 },
		{ eInventoryType::BRICKS_IN_BBB, eInventoryType::BRICKS, LOT_NULL, 1 },
		{ eInventoryType::BRICKS_IN_BBB, eInventoryType::BRICKS, BRICK, 0 } }) {
		GameMessages::MoveInventoryBatch other;
		other.srcBag = src;
		other.dstBag = dst;
		other.moveLOT = lot;
		other.count = count;
		other.bAllowPartial = true;
		EXPECT_TRUE(Deliver(other, *player, player.get()));
	}
	EXPECT_TRUE(SentPackets().empty());
	EXPECT_EQ(BagOf(hat->GetId()), eInventoryType::ITEMS);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 1u);

	// another player's client moves none of this player's bricks
	EXPECT_FALSE(Deliver(back, *player, other.get()));
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 1u);
}

// ---- Leaving brick mode (ActivateBrickMode) and recovery ----

// Entering brick mode changes nothing
TEST_F(BBBSessionTests, EnteringBrickModeChangesNothing) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { opened->GetId() }, 1, 0 });
	GameMessages::ActivateBrickMode enter;
	EXPECT_TRUE(Deliver(enter, *player, player.get()));
	EXPECT_EQ(BagOf(opened->GetId()), eInventoryType::MODELS_IN_BBB);
	EXPECT_TRUE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	EXPECT_TRUE(SentPackets().empty());
	// another player's leave is not this one's
	GameMessages::ActivateBrickMode leave;
	leave.enterFlag = false;
	EXPECT_FALSE(Deliver(leave, *player, other.get()));
	EXPECT_EQ(BagOf(opened->GetId()), eInventoryType::MODELS_IN_BBB);
}

// Leaving with no autosave: the opened models go back to MODELS with their ids, the bricks to BRICKS
TEST_F(BBBSessionTests, LeavingWithoutAnAutosaveGivesEverythingBack) {
	auto* const a = GiveModel(eInventoryType::MODELS_IN_BBB);
	const auto aId = a->GetId();
	const auto ugId = a->GetSubKey();
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Give(BRICK, 1, eInventoryType::BRICKS);

	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_EQ(BagOf(aId), eInventoryType::MODELS);
	EXPECT_EQ(inventory->FindItemById(aId)->GetSubKey(), ugId);
	EXPECT_EQ(BrickByBrick::ConfigObjectId(inventory->FindItemById(aId)->GetConfig(), u"blueprintid"), 0x1000000000000100LL);
	EXPECT_EQ(Count(eInventoryType::BRICKS_IN_BBB, BRICK), 0u);
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 5u);
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_TRUE(SentGame<GameMessages::RebuildBBBAutosaveMsg>().empty());

	// nothing left: leaving again sends nothing
	ClearSent();
	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_TRUE(SentPackets().empty());
}

// Leaving with an autosave: it is rebuilt into new model items (stored like a save, not placed), they replace the
// models that were open when it was made, the others go back; the bricks are settled like a save; the client is told
TEST_F(BBBSessionTests, LeavingWithAnAutosaveRebuildsItIntoModels) {
	auto* const used = GiveModel(eInventoryType::MODELS_IN_BBB);
	auto* const openedLater = GiveModel(eInventoryType::MODELS_IN_BBB);
	const auto usedId = used->GetId();
	const auto laterId = openedLater->GetId();
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	const auto sd0 = ToSd0(TWO_MODELS);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { sd0, { usedId }, 1, 0 });

	EXPECT_TRUE(LeaveBrickMode());

	ASSERT_EQ(db->unsplit.size(), 1u);
	EXPECT_EQ(db->unsplit[0].sd0, sd0);
	ASSERT_EQ(db->ugc.size(), 2u);
	EXPECT_TRUE(PlacedModels().empty());

	EXPECT_EQ(inventory->FindItemById(usedId), nullptr);
	EXPECT_EQ(BagOf(laterId), eInventoryType::MODELS);
	EXPECT_TRUE(Ids(eInventoryType::MODELS_IN_BBB).empty());
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 4u);

	// the rebuilt models: a model item each, its UGID the subkey, the live config with its blueprint
	std::set<uint64_t> blueprints;
	for (const auto& row : db->ugc) blueprints.insert(row.blueprintId);
	std::set<uint64_t> itemBlueprints;
	for (const auto& [id, item] : inventory->GetInventory(eInventoryType::MODELS)->GetItems()) {
		if (id == laterId) continue;
		EXPECT_EQ(item->GetLot(), BrickByBrick::MODEL_ITEM_LOT);
		EXPECT_EQ(item->GetCount(), 1u);
		const auto& config = item->GetConfig();
		EXPECT_EQ(BrickByBrick::ConfigObjectId(config, u"userModelID"), item->GetSubKey());
		EXPECT_EQ(Text(config, u"userModelBehaviors"), "0,0,0,0,0");
		EXPECT_EQ(Text(config, u"userModelHasBhvr"), "0");
		EXPECT_EQ(Text(config, u"userModelPhysicsType"), "2");
		EXPECT_EQ(Text(config, u"userModelBehaviorSourceIDs"), "0,0,0,0,0");
		EXPECT_EQ(Text(config, u"userModelOpt"), "1");
		EXPECT_EQ(Text(config, u"userModelMod"), "1");
		itemBlueprints.insert(BrickByBrick::ConfigObjectId(config, u"blueprintid"));
	}
	EXPECT_EQ(itemBlueprints, blueprints);

	EXPECT_FALSE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	const auto told = SentGame<GameMessages::RebuildBBBAutosaveMsg>();
	ASSERT_EQ(told.size(), 1u);
	EXPECT_EQ(told[0].count, 2);
	EXPECT_EQ(told[0].target, player->GetObjectID());
	EXPECT_EQ(SentKinds().back(), GameKind(MessageType::Game::REBUILD_BBB_AUTOSAVE_MSG));
}

// After a reload the models that were open are back in MODELS already: the rebuilt models still replace them
TEST_F(BBBSessionTests, ARebuiltAutosaveReplacesModelsAlreadyBackInModels) {
	auto* const reloaded = GiveModel(eInventoryType::MODELS);
	const auto id = reloaded->GetId();
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { id }, 1, 0 });
	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_EQ(inventory->FindItemById(id), nullptr);
	EXPECT_EQ(inventory->GetInventory(eInventoryType::MODELS)->GetItems().size(), 2u);
}

// An autosave that makes no model is held (kept for staff, never rebuilt again) and the models go back; a held autosave
// is left alone afterwards, and a new quick save replaces it
TEST_F(BBBSessionTests, AnAutosaveThatMakesNoModelIsHeld) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	const auto id = opened->GetId();
	Give(BRICK, 4, eInventoryType::BRICKS_IN_BBB);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { UNREADABLE, { id }, 1, 0 });

	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_EQ(BagOf(id), eInventoryType::MODELS);
	EXPECT_EQ(Count(eInventoryType::BRICKS, BRICK), 4u);
	const auto held = Database::Get()->GetBbbAutosave(player->GetObjectID());
	ASSERT_TRUE(held.has_value());
	EXPECT_NE(held->heldAt, 0);
	EXPECT_EQ(held->lxfml, UNREADABLE);
	EXPECT_EQ(held->sourceItems, (std::vector<LWOOBJID>{ id }));
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_TRUE(SentGame<GameMessages::RebuildBBBAutosaveMsg>().empty());

	// held: not tried again, and its models are not used up by it
	ClearSent();
	auto* const again = GiveModel(eInventoryType::MODELS_IN_BBB);
	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_EQ(BagOf(again->GetId()), eInventoryType::MODELS);
	EXPECT_EQ(Database::Get()->GetBbbAutosave(player->GetObjectID())->heldAt, held->heldAt);
	EXPECT_TRUE(db->ugc.empty());
	// held and nothing open: nothing at all
	ClearSent();
	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_TRUE(SentPackets().empty());

	// a new quick save replaces it, hold and all
	GameMessages::SetBBBAutosave autosave;
	autosave.lxfmlDataCompressed = ToSd0(TWO_MODELS);
	EXPECT_TRUE(Deliver(autosave, *player, player.get()));
	EXPECT_EQ(Database::Get()->GetBbbAutosave(player->GetObjectID())->heldAt, 0);
}

// An autosave cleared to nothing (only its header) is not rebuilt: it is deleted and the models go back
TEST_F(BBBSessionTests, AnEmptyAutosaveIsDeletedAndTheModelsGoBack) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB);
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { HEADER_ONLY, { opened->GetId() }, 1, 0 });
	EXPECT_TRUE(LeaveBrickMode());
	EXPECT_EQ(BagOf(opened->GetId()), eInventoryType::MODELS);
	EXPECT_FALSE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_TRUE(SentGame<GameMessages::RebuildBBBAutosaveMsg>().empty());
}

// The player's client reporting it loaded resolves a build left over from before (a disconnect or a crash)
TEST_F(BBBSessionTests, LoadingIntoTheWorldRecoversALeftOverBuild) {
	auto* const reloaded = GiveModel(eInventoryType::MODELS);
	const auto id = reloaded->GetId();
	Database::Get()->SetBbbAutosave(player->GetObjectID(), { ToSd0(TWO_MODELS), { id }, 1, 0 });

	GameMessages::PlayerLoaded loaded;
	loaded.playerID = player->GetObjectID();
	EXPECT_TRUE(Deliver(loaded, *player, player.get()));

	EXPECT_EQ(inventory->FindItemById(id), nullptr);
	EXPECT_EQ(db->ugc.size(), 2u);
	EXPECT_FALSE(Database::Get()->GetBbbAutosave(player->GetObjectID()).has_value());
	const auto told = SentGame<GameMessages::RebuildBBBAutosaveMsg>();
	ASSERT_EQ(told.size(), 1u);
	EXPECT_EQ(told[0].count, 2);
}

// ---- Model metadata (FetchModelMetadataRequest) ----

// One of the player's own models: its UG data from the item, the blueprint data from the stored build
TEST_F(BBBSessionTests, TheMetadataOfAnOwnModelComesFromItsItemAndBuild) {
	GameMessages::BBBSaveRequest save;
	save.lxfmlDataCompressed = ToSd0(TWO_MODELS);
	ASSERT_TRUE(Deliver(save, *player, player.get()));
	ASSERT_FALSE(db->ugc.empty());
	auto* const model = GiveModel(eInventoryType::MODELS, static_cast<LWOOBJID>(db->ugc[0].blueprintId));
	ClearSent();

	GameMessages::FetchModelMetadataRequest fetch;
	fetch.ugID = model->GetSubKey();
	fetch.objectID = 77;
	fetch.requestorID = player->GetObjectID();
	fetch.context = 4;
	EXPECT_TRUE(Deliver(fetch, *player, player.get()));
	const auto answers = SentGame<GameMessages::FetchModelMetadataResponse>();
	ASSERT_EQ(answers.size(), 1u);
	const auto& answer = answers[0];
	EXPECT_EQ(answer.ugID, model->GetSubKey());
	EXPECT_EQ(answer.objectID, 77);
	EXPECT_EQ(answer.context, 4);
	EXPECT_TRUE(answer.bHasUGData);
	EXPECT_EQ(answer.ugData.userModelID, model->GetSubKey());
	EXPECT_EQ(answer.ugData.blueprintID, static_cast<LWOOBJID>(db->ugc[0].blueprintId));
	EXPECT_EQ(answer.ugData.userModelBehaviors, (std::vector<LWOOBJID>{ 10447, 0, 0, 0, 0 }));
	EXPECT_TRUE(answer.bHasBPData);
	EXPECT_EQ(answer.bpData.blueprintID, static_cast<LWOOBJID>(db->ugc[0].blueprintId));
	EXPECT_EQ(answer.bpData.numberOfBricks, 1);

	// nobody's model: neither part
	ClearSent();
	fetch.ugID = 0x1000000000008888LL;
	EXPECT_TRUE(Deliver(fetch, *player, player.get()));
	const auto none = SentGame<GameMessages::FetchModelMetadataResponse>();
	ASSERT_EQ(none.size(), 1u);
	EXPECT_FALSE(none[0].bHasUGData);
	EXPECT_FALSE(none[0].bHasBPData);
}

// ---- The save file ----

// A build open when the player is saved is kept in the charxml and loads back as the player's models and bricks: the
// same ids, subkeys, counts and model config
TEST_F(BBBSessionTests, AnOpenBuildIsSavedAndLoadsBackIntoModelsAndBricks) {
	auto* const opened = GiveModel(eInventoryType::MODELS_IN_BBB, 0x1000000000000333LL);
	const auto modelId = opened->GetId();
	const auto ugId = opened->GetSubKey();
	auto* const bricks = Give(BRICK, 7, eInventoryType::BRICKS_IN_BBB);
	const auto bricksId = bricks->GetId();

	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse("<obj v=\"1\"><char cc=\"0\"/><inv><bag/><items/></inv></obj>"), tinyxml2::XML_SUCCESS);
	inventory->WriteSaveData(doc);

	Entity next(0x1000000000000999LL, info);
	auto* const loaded = next.AddComponent<InventoryComponent>(-1);
	loaded->LoadXml(doc);
	auto* const model = loaded->FindItemById(modelId);
	ASSERT_NE(model, nullptr);
	EXPECT_EQ(model->GetInventory()->GetType(), eInventoryType::MODELS);
	EXPECT_EQ(model->GetLot(), BrickByBrick::MODEL_ITEM_LOT);
	EXPECT_EQ(model->GetSubKey(), ugId);
	EXPECT_EQ(BrickByBrick::ConfigObjectId(model->GetConfig(), u"blueprintid"), 0x1000000000000333LL);
	EXPECT_EQ(BrickByBrick::ConfigObjectId(model->GetConfig(), u"userModelID"), ugId);
	EXPECT_EQ(Text(model->GetConfig(), u"userModelBehaviors"), "10447,0,0,0,0");
	auto* const brick = loaded->FindItemById(bricksId);
	ASSERT_NE(brick, nullptr);
	EXPECT_EQ(brick->GetInventory()->GetType(), eInventoryType::BRICKS);
	EXPECT_EQ(brick->GetCount(), 7u);
	EXPECT_TRUE(loaded->GetInventory(eInventoryType::MODELS_IN_BBB)->GetItems().empty());
	EXPECT_TRUE(loaded->GetInventory(eInventoryType::BRICKS_IN_BBB)->GetItems().empty());

	// written again, the same
	tinyxml2::XMLDocument again;
	ASSERT_EQ(again.Parse("<obj v=\"1\"><char cc=\"0\"/><inv><bag/><items/></inv></obj>"), tinyxml2::XML_SUCCESS);
	loaded->WriteSaveData(again);
	Entity third(0x1000000000000998LL, info);
	auto* const reloaded = third.AddComponent<InventoryComponent>(-1);
	reloaded->LoadXml(again);
	ASSERT_NE(reloaded->FindItemById(modelId), nullptr);
	EXPECT_EQ(reloaded->FindItemById(modelId)->GetInventory()->GetType(), eInventoryType::MODELS);
	EXPECT_EQ(reloaded->FindItemById(modelId)->GetSubKey(), ugId);
	EXPECT_EQ(reloaded->FindItemById(bricksId)->GetCount(), 7u);
}

// ---- Which models the UGC server makes ----
// The client draws an object from its blueprint's UGC files only when its config has a blueprintid (the
// BlueprintComponent then asks for the blueprint's NIF); every other model is drawn from its LOT's RenderComponent,
// the NIF the client ships with. So a premade model is placed as its own LOT without a blueprint, and nothing about
// it is given to the UGC server.

// A premade model item placed on the property: its own LOT, no blueprint, no ugc row
TEST_F(BBBSessionTests, APlacedPremadeModelUsesTheClientsOwnModel) {
	auto* const premade = Give(PREMADE, 1, eInventoryType::MODELS);
	const auto modelId = property->PlaceModelFromItem(*player, *premade, NiPoint3(1.0f, 2.0f, 3.0f), QuatUtils::IDENTITY);
	ASSERT_NE(modelId, LWOOBJID_EMPTY);

	const auto models = PlacedModels();
	ASSERT_EQ(models.size(), 1u);
	EXPECT_EQ(models[0].lot, PREMADE);
	EXPECT_EQ(models[0].blueprintId, LWOOBJID_EMPTY);
	EXPECT_TRUE(db->ugc.empty());
	EXPECT_TRUE(db->unsplit.empty());
}

// A brick built model item placed on the property: LOT 14 with its blueprint (the client loads the UGC NIF), and
// placing it makes no new ugc row (the one its save made is used)
TEST_F(BBBSessionTests, APlacedBrickBuiltModelUsesItsBlueprint) {
	auto* const model = GiveModel(eInventoryType::MODELS, 0x1000000000000444LL);
	const auto modelId = property->PlaceModelFromItem(*player, *model, NiPoint3(1.0f, 2.0f, 3.0f), QuatUtils::IDENTITY);
	ASSERT_NE(modelId, LWOOBJID_EMPTY);

	const auto models = PlacedModels();
	ASSERT_EQ(models.size(), 1u);
	EXPECT_EQ(models[0].lot, BrickByBrick::MODEL_OBJECT_LOT);
	EXPECT_EQ(models[0].blueprintId, 0x1000000000000444LL);
	EXPECT_TRUE(db->ugc.empty());
}
