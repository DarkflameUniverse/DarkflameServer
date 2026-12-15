#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Amf3.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDPropertyEntranceComponentTable.h"
#include "CDPropertyTemplateTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "HeadspacePicker.h"
#include "PropertyEntranceComponent.h"
#include "ZoneFile.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <set>

using namespace GameMessageTestUtils;

namespace {
	CDPropertyTemplate Row(const uint32_t id, const uint32_t map, const uint32_t type) {
		CDPropertyTemplate row{};
		row.id = id;
		row.mapID = map;
		row.type = type;
		return row;
	}

	// The PropertyTemplate rows the Headspace maps have locally, out of order, with a normal property, the Headspace row
	// whose map has no files (357) and a second row for one map
	std::vector<CDPropertyTemplate> Templates() {
		return {
			Row(25307, 365, 3), Row(25146, 1150, 0), Row(25299, 334, 3), Row(25249, 357, 3), Row(25300, 358, 3),
			Row(25301, 359, 3), Row(25302, 345, 3), Row(25303, 361, 3), Row(25304, 362, 3), Row(25305, 363, 3),
			Row(25306, 364, 3), Row(25308, 334, 3),
		};
	}

	bool Loadable(const LWOMAPID map) { return map != 357; }

	// A map with no property path name: the zone's display name
	std::string ZoneName(const LWOMAPID map) { return HeadspacePicker::SlotName(map, std::nullopt); }

	std::string StringArg(const AMFArrayValue& args, const std::string& key) {
		const auto* const value = args.Get<std::string>(key);
		return value ? value->GetValue() : "<missing>";
	}

	// MessageBoxRespond as the picker sends it on OK or Cancel
	GameMessages::MessageBoxRespond Answer(const int32_t button, const std::u16string& userData) {
		GameMessages::MessageBoxRespond msg;
		msg.iButton = button;
		msg.identifier = std::u16string(HeadspacePicker::AnswerIdentifier);
		msg.userData = userData;
		return msg;
	}
}

// The picker has five slots and there are more Headspace maps: the one the player is at comes first, then the others
// in template order, each map once, only maps the server can load and never a normal property
TEST(HeadspacePickerTests, ChooseMapsPutsTheOneAtHandFirst) {
	const auto templates = Templates();
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 334, Loadable), (std::vector<LWOMAPID>{ 334, 358, 359, 345, 361 }));
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 365, Loadable), (std::vector<LWOMAPID>{ 365, 334, 358, 359, 345 }));
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 345, Loadable), (std::vector<LWOMAPID>{ 345, 334, 358, 359, 361 }));
	// not a Headspace, or not loadable: not put first
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 1150, Loadable), (std::vector<LWOMAPID>{ 334, 358, 359, 345, 361 }));
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 357, Loadable), (std::vector<LWOMAPID>{ 334, 358, 359, 345, 361 }));
	// fewer maps than slots
	EXPECT_EQ(HeadspacePicker::ChooseMaps(templates, 345, [](LWOMAPID map) { return map == 334 || map == 345; }), (std::vector<LWOMAPID>{ 345, 334 }));
	EXPECT_TRUE(HeadspacePicker::ChooseMaps(templates, 334, [](LWOMAPID) { return false; }).empty());
	EXPECT_TRUE(HeadspacePicker::ChooseMaps({ Row(25146, 1150, 0) }, 1150, Loadable).empty());
}

// The window reads HomeSpace0N_Name and HomeSpace0N_mapID; a slot with no map has neither, so the window hides it
TEST(HeadspacePickerTests, StartCarriesASlotPerMap) {
	const auto msg = HeadspacePicker::MakeStart(0x1000000000000001LL, { 345, 334 }, ZoneName);
	EXPECT_EQ(msg.target, 0x1000000000000001LL);
	EXPECT_EQ(msg.strMessageName, "StartHomeSpaceCustomization");
	EXPECT_EQ(msg.args.GetAssociative().size(), 4u);
	EXPECT_TRUE(msg.args.GetDense().empty());
	EXPECT_EQ(StringArg(msg.args, "HomeSpace01_Name"), "%[ZoneTable_345_DisplayDescription]");
	EXPECT_EQ(StringArg(msg.args, "HomeSpace01_mapID"), "345");
	EXPECT_EQ(StringArg(msg.args, "HomeSpace02_Name"), "%[ZoneTable_334_DisplayDescription]");
	EXPECT_EQ(StringArg(msg.args, "HomeSpace02_mapID"), "334");
	EXPECT_EQ(msg.args.Get("HomeSpace03_mapID"), nullptr);

	// never more than the window's five
	const auto full = HeadspacePicker::MakeStart(1, { 334, 358, 359, 345, 361, 362, 363 }, ZoneName);
	EXPECT_EQ(full.args.GetAssociative().size(), 10u);
	EXPECT_EQ(StringArg(full.args, "HomeSpace05_mapID"), "361");
	EXPECT_EQ(full.args.Get("HomeSpace06_mapID"), nullptr);
}

// A slot is named by its map's property path (the one its template's spawnName names): the Headspace maps' paths are
// "homespace", with display names such as "Homespace" and "Hs custom map 3". A map without one is named by its zone.
TEST(HeadspacePickerTests, SlotNamesComeFromThePropertyPath) {
	ZoneFile zone;
	Path movement;
	movement.pathType = PathType::Movement;
	movement.pathName = "homespace";
	zone.paths.push_back(movement);
	Path other;
	other.pathType = PathType::Property;
	other.pathName = "elsewhere";
	other.property.displayName = "Elsewhere";
	zone.paths.push_back(other);
	EXPECT_EQ(HeadspacePicker::PropertyPathName(zone, "homespace"), std::nullopt);

	Path property;
	property.pathType = PathType::Property;
	property.pathName = "homespace";
	property.property.displayName = "Hs custom map 3";
	zone.paths.push_back(property);
	EXPECT_EQ(HeadspacePicker::PropertyPathName(zone, "homespace"), std::optional<std::string>("Hs custom map 3"));

	zone.paths.back().property.displayName.clear();
	EXPECT_EQ(HeadspacePicker::PropertyPathName(zone, "homespace"), std::nullopt);

	EXPECT_EQ(HeadspacePicker::SlotName(358, std::optional<std::string>("Hs custom map 3")), "Hs custom map 3");
	EXPECT_EQ(HeadspacePicker::SlotName(358, std::nullopt), "%[ZoneTable_358_DisplayDescription]");

	const auto msg = HeadspacePicker::MakeStart(1, { 334, 358 }, [](const LWOMAPID map) { return map == 358 ? std::string("Hs custom map 3") : std::string("Homespace"); });
	EXPECT_EQ(StringArg(msg.args, "HomeSpace01_Name"), "Homespace");
	EXPECT_EQ(StringArg(msg.args, "HomeSpace02_Name"), "Hs custom map 3");
}

// UIMessageServerToSingleClient: the AMF3 args (an associative array of strings, keys in order), then the name
TEST(HeadspacePickerTests, StartBytes) {
	const auto msg = HeadspacePicker::MakeStart(1, { 334 }, ZoneName);
	RakNet::BitStream bitStream;
	msg.Serialize(bitStream);
	EXPECT_PACKET_EQ(FromHex(
		"09 01 21 48 6f 6d 65 53 70 61 63 65 30 31 5f 4e 61 6d 65 06 47 25 5b 5a 6f 6e 65 54 61 62 6c 65 5f 33 33 34 5f 44 "
		"69 73 70 6c 61 79 44 65 73 63 72 69 70 74 69 6f 6e 5d 23 48 6f 6d 65 53 70 61 63 65 30 31 5f 6d 61 70 49 44 06 07 "
		"33 33 34 01 1b 00 00 00 53 74 61 72 74 48 6f 6d 65 53 70 61 63 65 43 75 73 74 6f 6d 69 7a 61 74 69 6f 6e"), FromBitStream(bitStream));

	const auto full = HeadspacePicker::MakeStart(1, { 334, 358, 359, 345, 361 }, ZoneName);
	const auto copy = RoundTrip(full);
	EXPECT_EQ(copy.strMessageName, full.strMessageName);
	for (const auto& [key, value] : full.args.GetAssociative()) {
		EXPECT_EQ(StringArg(copy.args, key), StringArg(full.args, key)) << key;
	}
}

// What the picker's OK sends: MessageBoxRespond iButton 1, identifier HomeSpaceCustomizationConfirmed, userData the
// slot's map ID
TEST(HeadspacePickerTests, AnswerBytes) {
	const auto bytes = FromHex(
		"01 00 00 00 1f 00 00 00 48 00 6f 00 6d 00 65 00 53 00 70 00 61 00 63 00 65 00 43 00 75 00 73 00 74 00 6f 00 6d 00 "
		"69 00 7a 00 61 00 74 00 69 00 6f 00 6e 00 43 00 6f 00 6e 00 66 00 69 00 72 00 6d 00 65 00 64 00 03 00 00 00 33 00 "
		"35 00 38 00");
	RakNet::BitStream bitStream(const_cast<unsigned char*>(bytes.bytes.data()), bytes.bytes.size(), false);
	GameMessages::MessageBoxRespond msg;
	ASSERT_TRUE(msg.Deserialize(bitStream));
	EXPECT_EQ(bitStream.GetNumberOfUnreadBits(), 0);
	EXPECT_EQ(msg.iButton, 1);
	EXPECT_TRUE(HeadspacePicker::IsAnswer(msg));
	EXPECT_EQ(msg.userData, u"358");
	EXPECT_EQ(HeadspacePicker::ChosenMap(msg, { 334, 358 }), LWOMAPID{ 358 });

	const auto copy = RoundTrip(Answer(0, u""));
	EXPECT_EQ(copy.iButton, 0);
	EXPECT_EQ(copy.identifier, HeadspacePicker::AnswerIdentifier);
}

// Only an OK naming a map the picker offered chooses one
TEST(HeadspacePickerTests, ChosenMap) {
	const std::vector<LWOMAPID> offered = { 334, 358, 345 };
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(1, u"345"), offered), LWOMAPID{ 345 });
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(0, u"345"), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(0, u""), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(1, u""), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(1, u"365"), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(1, u"1150"), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(1, u"34x"), offered), std::nullopt);
	EXPECT_EQ(HeadspacePicker::ChosenMap(Answer(2, u"345"), offered), std::nullopt);

	auto other = Answer(1, u"345");
	other.identifier = u"someOtherBox";
	EXPECT_FALSE(HeadspacePicker::IsAnswer(other));
	EXPECT_EQ(HeadspacePicker::ChosenMap(other, offered), std::nullopt);
}

// The answer reaches the player's CharacterComponent: handled once, only while a picker is open and only from the
// player that sent it to themselves
class HeadspacePickerAnswerTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID SOURCE = 0x0000400000000009LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Character> character;
	CharacterComponent* characterComponent{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		info.lot = 1;
		entity = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		characterComponent = entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		Game::entityManager->_addEntity(entity.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
		CDClientManager::GetEntriesMutable<CDPropertyEntranceComponentTable>().clear();
		TearDownDependencies();
	}

	bool Deliver(GameMessages::MessageBoxRespond msg, Entity* const sender) {
		msg.target = PLAYER;
		GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return entity->HandleMsg(event);
	}
};

TEST_F(HeadspacePickerAnswerTests, AnsweredOnceFromThePlayer) {
	// no picker open
	EXPECT_FALSE(Deliver(Answer(1, u"334"), entity.get()));

	characterComponent->SetHeadspacePicker(SOURCE, { 334, 345 });
	// another player's, an address without a player, another box's
	EXPECT_FALSE(Deliver(Answer(1, u"334"), other.get()));
	EXPECT_FALSE(Deliver(Answer(1, u"334"), nullptr));
	auto otherBox = Answer(1, u"334");
	otherBox.identifier = u"someOtherBox";
	EXPECT_FALSE(Deliver(otherBox, entity.get()));
	EXPECT_EQ(characterComponent->GetHeadspacePickerSource(), SOURCE);

	EXPECT_TRUE(Deliver(Answer(1, u"334"), entity.get()));
	EXPECT_EQ(characterComponent->GetHeadspacePickerSource(), LWOOBJID_EMPTY);
	EXPECT_TRUE(characterComponent->GetHeadspacePickerMaps().empty());
	EXPECT_FALSE(Deliver(Answer(1, u"334"), entity.get()));
}

TEST_F(HeadspacePickerAnswerTests, CancelClosesIt) {
	characterComponent->SetHeadspacePicker(SOURCE, { 334 });
	EXPECT_TRUE(Deliver(Answer(0, u""), entity.get()));
	EXPECT_EQ(characterComponent->GetHeadspacePickerSource(), LWOOBJID_EMPTY);
}

// The entrance shows the picker only when its map's template is a Headspace's
TEST_F(HeadspacePickerAnswerTests, HeadspaceEntrance) {
	auto& rows = CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>();
	rows.push_back(Row(25299, 334, 3));
	rows.push_back(Row(25146, 1150, 0));
	auto& entrances = CDClientManager::GetEntriesMutable<CDPropertyEntranceComponentTable>();
	entrances.push_back(CDPropertyEntranceComponent{ 62, 334, "homespace", false, "" });
	entrances.push_back(CDPropertyEntranceComponent{ 6, 1150, "AG", false, "" });

	info.lot = 2100238;
	Entity headspace(SOURCE, info);
	auto* const headspaceEntrance = headspace.AddComponent<PropertyEntranceComponent>(62);
	headspaceEntrance->LoadDataFromTemplate();
	info.lot = 14216;
	Entity ag(SOURCE + 1, info);
	auto* const agEntrance = ag.AddComponent<PropertyEntranceComponent>(6);
	agEntrance->LoadDataFromTemplate();

	EXPECT_EQ(headspaceEntrance->GetMapID(), 334);
	EXPECT_TRUE(headspaceEntrance->IsHeadspaceEntrance());
	EXPECT_FALSE(agEntrance->IsHeadspaceEntrance());
}
