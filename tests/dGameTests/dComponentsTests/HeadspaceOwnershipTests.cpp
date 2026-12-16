// A Headspace (the world's PropertyTemplate row has type 3) has no vendor: the first entry of the player whose property
// clone the instance is claims it. With rent on, the claim pays the template's first rent as the rent system takes it.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <ctime>
#include <map>
#include <utility>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PlayerManager.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "PropertyRentRules.h"
#include "PropertyVendorComponent.h"
#include "PropertyRent.h"
#include "BrickByBrick.h"
#include "EffectsMessages.h"
#include "User.h"
#include "dConfig.h"
#include "eLootSourceType.h"
#include "ePropertyPrivacyOption.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// The properties table, by (map, clone)
	class PropertyDatabase : public TestSQLDatabase {
	public:
		std::map<std::pair<LWOMAPID, LWOCLONEID>, IProperty::Info> properties;
		std::map<LWOOBJID, LWOCLONEID> characterClones;
		std::vector<std::pair<LWOOBJID, int32_t>> privacyWrites;
		uint32_t insertedTemplate{};
		// property id: the rent paid and when the next is due
		std::map<LWOOBJID, std::pair<int64_t, int64_t>> rents;

		void SetPropertyRent(const LWOOBJID propertyId, const int64_t amount, const int64_t due) override { rents[propertyId] = { amount, due }; expired.erase(propertyId); }
		// property id: the due date its expiry was handled at
		std::map<LWOOBJID, int64_t> expired;
		void SetPropertyRentExpired(const LWOOBJID propertyId, const int64_t expiredAt) override { expired[propertyId] = expiredAt; }
		std::vector<OwnedProperty> GetPropertiesOfOwner(const LWOOBJID ownerId) override {
			std::vector<OwnedProperty> owned;
			for (const auto& [key, info] : properties) {
				if (info.ownerId != ownerId) continue;
				const auto rent = rents.find(info.id);
				const auto handled = expired.find(info.id);
				owned.push_back({ info.id, info.zoneId, info.privacyOption, rent == rents.end() ? 0 : rent->second.second, info.name,
					handled == expired.end() ? 0 : handled->second });
			}
			return owned;
		}
		// The placed models (of every property) and the mail sent
		std::vector<IPropertyContents::Model> models;
		std::vector<MailInfo> mail;
		std::vector<IPropertyContents::Model> GetPropertyModels(const LWOOBJID&) override { return models; }
		void RemoveModel(const LWOOBJID& modelId) override { std::erase_if(models, [&](const auto& model) { return model.id == modelId; }); }
		void InsertNewMail(const MailInfo& sent) override { mail.push_back(sent); }
		int64_t GetPropertyRentDue(const LWOOBJID propertyId) override {
			const auto it = rents.find(propertyId);
			return it == rents.end() ? 0 : it->second.second;
		}

		std::optional<IProperty::Info> GetPropertyInfo(const LWOMAPID mapId, const LWOCLONEID cloneId) override {
			const auto it = properties.find({ mapId, cloneId });
			if (it == properties.end()) return std::nullopt;
			return it->second;
		}
		std::optional<IProperty::Info> GetPropertyInfo(const LWOOBJID id) override {
			for (const auto& [key, info] : properties) if (info.id == id) return info;
			return std::nullopt;
		}
		void InsertNewProperty(const IProperty::Info& info, const uint32_t templateId, const LWOZONEID& zoneId) override {
			auto stored = info;
			stored.zoneId = zoneId.GetMapID();
			stored.privacyOption = 0;
			properties[{ zoneId.GetMapID(), zoneId.GetCloneID() }] = stored;
			insertedTemplate = templateId;
		}
		void SetPropertyPrivacy(const LWOOBJID propertyId, const int32_t privacyOption) override {
			privacyWrites.emplace_back(propertyId, privacyOption);
			for (auto& [key, info] : properties) if (info.id == propertyId) info.privacyOption = privacyOption;
		}
		void UpdatePropertyModerationInfo(const IProperty::Info& info) override {
			for (auto& [key, stored] : properties) if (stored.id == info.id) stored.privacyOption = info.privacyOption;
		}
		std::optional<ICharInfo::Info> GetCharacterInfo(const LWOOBJID id) override {
			const auto it = characterClones.find(id);
			if (it == characterClones.end()) return std::nullopt;
			ICharInfo::Info info;
			info.id = id;
			info.name = "player";
			info.cloneId = it->second;
			return info;
		}
		IObjectIdTracker::Range GetPersistentIdRange() override { return { .minID = 0x1000, .maxID = 0x2000 }; }
	};
}

class HeadspaceOwnershipTests : public GameDependenciesTest {
protected:
	// The test world is map 1, clone 0
	static constexpr LWOOBJID PLAQUE = 0x0000400000000007LL;
	static constexpr LWOOBJID PLAYER_ID = 0x1000000000000001LL;
	static constexpr uint32_t TEMPLATE = 25299;

	struct Player {
		std::unique_ptr<User> user;
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
	};

	PropertyDatabase* db{};
	std::unique_ptr<Entity> plaque;
	std::vector<std::unique_ptr<Player>> players;

	void SetUp() override {
		SetUpDependencies();
		db = new PropertyDatabase();
		Database::_setDatabase(db);
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ZoneTable (zoneID INTEGER, DisplayDescription TEXT);");
		CDClientDatabase::ExecuteDML("INSERT INTO ZoneTable VALUES (1, 'Test World');");
		// The local Headspace rows: price 1 for 29999 days
		CDClientDatabase::ExecuteDML("INSERT INTO PropertyTemplate VALUES (25299, 1, '', 'spawn', 1, 29999, 1, 1);");
		SetRent(false);
	}

	void TearDown() override {
		for (auto& player : players) {
			PlayerManager::RemovePlayer(player->entity.get());
			Game::entityManager->_removeEntity(player->entity->GetObjectID());
			player->entity->SetCharacter(nullptr);
		}
		players.clear();
		plaque.reset();
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
		TearDownDependencies();
	}

	static void SetTemplateType(const uint32_t type) {
		CDPropertyTemplate row{};
		row.id = TEMPLATE;
		row.mapID = 1;
		row.type = type;
		row.sizecode = 2;
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().push_back(row);
	}

	PropertyManagementComponent* MakePlaque() {
		plaque.reset();
		info.lot = 3315;
		info.settings.Insert<std::u16string>(u"propertyName", u"homespace");
		plaque = std::make_unique<Entity>(PLAQUE, info);
		info.settings = {};
		return plaque->AddComponent<PropertyManagementComponent>(-1);
	}

	// A player whose property clone is cloneId (this world is clone 0)
	Entity& Join(const LWOOBJID id, const LWOCLONEID cloneId) {
		db->characterClones[id] = cloneId;
		auto& player = *players.emplace_back(std::make_unique<Player>());
		info.lot = 1;
		player.user = std::make_unique<User>(ClientAddress(), "player", "key");
		player.character = std::make_unique<Character>(id, player.user.get());
		player.character->UpdateFromDatabase();
		player.entity = std::make_unique<Entity>(id, info);
		player.entity->SetCharacter(player.character.get());
		player.character->SetEntity(player.entity.get());
		player.entity->AddComponent<CharacterComponent>(-1, player.character.get(), ClientAddress())->InitializeStatisticsFromString("");
		Game::entityManager->_addEntity(player.entity.get());
		PlayerManager::AddPlayer(player.entity.get());
		return *player.entity;
	}

	dServerMock& Server() { return *static_cast<dServerMock*>(Game::server); }

	static void SetRent(const bool on) { Game::config->SetDatabaseValues({ { "property_rent_enabled", on ? "1" : "0" } }, {}); }
	static int64_t Coins(Entity& player) { return player.GetComponent<CharacterComponent>()->GetCoins(); }
	static void SetCoins(Entity& player, const int64_t coins) { player.GetComponent<CharacterComponent>()->SetCoins(coins, eLootSourceType::NONE); }
};

// The owner's first entry claims it: their property, private, of this world's template and clone
TEST_F(HeadspaceOwnershipTests, FirstEntryOfTheOwnerClaimsIt) {
	SetTemplateType(3);
	auto* const property = MakePlaque();
	EXPECT_TRUE(property->IsHeadspace());
	auto& player = Join(PLAYER_ID, 0);

	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(property->GetPrivacyOption(), PropertyPrivacyOption::Private);
	const auto saved = db->GetPropertyInfo(LWOMAPID{ 1 }, LWOCLONEID{ 0 });
	ASSERT_TRUE(saved.has_value());
	EXPECT_EQ(saved->ownerId, player.GetCharacter()->GetID());
	EXPECT_EQ(saved->cloneId, 0u);
	EXPECT_EQ(saved->privacyOption, static_cast<int32_t>(PropertyPrivacyOption::Private));
	EXPECT_EQ(db->insertedTemplate, TEMPLATE);

	// Arriving again changes nothing
	const auto id = property->GetId();
	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetId(), id);
	EXPECT_EQ(db->properties.size(), 1u);
}

// The property data the plaque then gives names them the owner, so build mode is open to them straight away
TEST_F(HeadspaceOwnershipTests, PropertyDataNamesTheOwner) {
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	property->OnPlayerArriving(player);

	Server().ClearSentPackets();
	// to every player here (only them)
	property->OnQueryPropertyData(&player, UNASSIGNED_SYSTEM_ADDRESS);
	const auto sent = SentGameMessages<GameMessages::DownloadPropertyData>(Server().GetSentPackets());
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].ownerId, PLAYER_ID);
	EXPECT_EQ(sent[0].propertyType, 3u);
	EXPECT_EQ(sent[0].accessType, static_cast<uint8_t>(PropertyPrivacyOption::Private));
	// rent off: free, with no period. The template's (1 coin each 29999 days) with no due date made the client show
	// the claimed Headspace as lapsed, as if never rented
	EXPECT_EQ(sent[0].minPrice, 0);
	EXPECT_EQ(sent[0].rentalPeriod, 0);
	EXPECT_EQ(sent[0].rentAmount, 0);
	EXPECT_EQ(sent[0].periodType, 0);
	EXPECT_EQ(sent[0].reputationPerMin, 1);
	EXPECT_EQ(sent[0].rentDueDate, 0);
	EXPECT_EQ(sent[0].dueDateOfMonth, 0u);
	EXPECT_TRUE(property->CanBuild(player));
	// the claimed row as a reload of the world reads it: its clone, name and claim time
	const auto saved = db->GetPropertyInfo(LWOMAPID{ 1 }, LWOCLONEID{ 0 });
	ASSERT_TRUE(saved.has_value());
	EXPECT_EQ(sent[0].cloneId, saved->cloneId);
	EXPECT_EQ(GeneralUtils::UTF16ToWTF8(sent[0].name), saved->name);
	EXPECT_GT(sent[0].rentalDate, 0u);
}

// renew is always 0, whatever the access: the plaque sends 0 and resets anything else to it
TEST_F(HeadspaceOwnershipTests, PropertyDataRenewIsZero) {
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	property->OnPlayerArriving(player);
	property->SetPrivacyOption(PropertyPrivacyOption::Friends);

	Server().ClearSentPackets();
	property->OnQueryPropertyData(&player, UNASSIGNED_SYSTEM_ADDRESS);
	const auto sent = SentGameMessages<GameMessages::DownloadPropertyData>(Server().GetSentPackets());
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].accessType, static_cast<uint8_t>(PropertyPrivacyOption::Friends));
	EXPECT_EQ(sent[0].renew, 0u);
}

// Rent on: the data carries the claim's due date and its day of the month
TEST_F(HeadspaceOwnershipTests, PropertyDataCarriesTheRentDue) {
	SetRent(true);
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 1);
	property->OnPlayerArriving(player);
	ASSERT_EQ(db->rents.count(property->GetId()), 1u);
	const auto due = db->rents.at(property->GetId()).second;

	Server().ClearSentPackets();
	property->OnQueryPropertyData(&player, UNASSIGNED_SYSTEM_ADDRESS);
	const auto sent = SentGameMessages<GameMessages::DownloadPropertyData>(Server().GetSentPackets());
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].rentDueDate, due);
	EXPECT_EQ(sent[0].dueDateOfMonth, PropertyRentRules::DayOfMonth(due));
	// the template's rent: 1 coin each 29999 days
	EXPECT_EQ(sent[0].minPrice, 1);
	EXPECT_EQ(sent[0].rentalPeriod, 29999);
	EXPECT_EQ(sent[0].periodType, 1);
}

// Only the owner gets the real due date: the client warns whoever has one an hour before it
TEST_F(HeadspaceOwnershipTests, OnlyTheOwnerGetsTheRentDue) {
	SetRent(true);
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& owner = Join(PLAYER_ID, 0);
	SetCoins(owner, 1);
	property->OnPlayerArriving(owner);
	ASSERT_EQ(db->rents.count(property->GetId()), 1u);
	const auto due = db->rents.at(property->GetId()).second;
	auto& visitor = Join(PLAYER_ID + 1, 0);

	Server().ClearSentPackets();
	property->OnQueryPropertyData(&visitor, UNASSIGNED_SYSTEM_ADDRESS);
	const auto sent = SentGameMessages<GameMessages::DownloadPropertyData>(Server().GetSentPackets());
	ASSERT_EQ(sent.size(), 2u);
	std::vector<int64_t> dues{ sent[0].rentDueDate, sent[1].rentDueDate };
	std::sort(dues.begin(), dues.end());
	EXPECT_EQ(dues, (std::vector<int64_t>{ 0, due }));
	for (const auto& msg : sent) {
		EXPECT_EQ(msg.dueDateOfMonth, msg.rentDueDate == 0 ? 0u : PropertyRentRules::DayOfMonth(due));
		// the rent itself is the same for everyone; without the due date the period goes too, or the client would
		// take the property as lapsed
		EXPECT_EQ(msg.minPrice, 1);
		EXPECT_EQ(msg.periodType, msg.rentDueDate == 0 ? 0 : 1);
	}
}

// The plaque's Renew (to the plaque): one more term, paid now; the answer goes to the plaque
class PropertyRenewTests : public HeadspaceOwnershipTests {
protected:
	PropertyManagementComponent* property{};
	Entity* player{};

	void SetUp() override {
		HeadspaceOwnershipTests::SetUp();
		SetRent(true);
		SetTemplateType(3);
		property = MakePlaque();
		player = &Join(PLAYER_ID, 0);
		SetCoins(*player, 1);
		property->OnPlayerArriving(*player);
		ASSERT_EQ(property->GetOwnerId(), PLAYER_ID);
		Server().ClearSentPackets();
	}

	std::vector<GameMessages::RenewPropertyResult> Results() { return SentGameMessages<GameMessages::RenewPropertyResult>(Server().GetSentPackets()); }
};

// Early: from the old due date, never refused
TEST_F(PropertyRenewTests, AnEarlyRenewExtendsFromTheDueDate) {
	const auto due = static_cast<int64_t>(std::time(nullptr)) + 10 * PropertyRentRules::DAY;
	db->rents[property->GetId()] = { 1, due };
	SetCoins(*player, 5);

	property->OnRenewProperty(*player);
	EXPECT_EQ(Coins(*player), 4);
	EXPECT_EQ(db->rents.at(property->GetId()), (std::pair<int64_t, int64_t>{ 1, due + 29999LL * PropertyRentRules::DAY }));
	const auto results = Results();
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].target, PLAQUE);
	EXPECT_TRUE(results[0].result);
	EXPECT_EQ(results[0].newExpiration, due + 29999LL * PropertyRentRules::DAY);
	EXPECT_EQ(results[0].remainingMoney, 4);
}

// Lapsed: from now
TEST_F(PropertyRenewTests, ALapsedRenewExtendsFromNow) {
	db->rents[property->GetId()] = { 1, 1000 };
	SetCoins(*player, 1);

	const auto before = static_cast<int64_t>(std::time(nullptr));
	property->OnRenewProperty(*player);
	EXPECT_EQ(Coins(*player), 0);
	const auto due = db->rents.at(property->GetId()).second;
	EXPECT_GE(due, before + 29999LL * PropertyRentRules::DAY);
	EXPECT_LE(due, static_cast<int64_t>(std::time(nullptr)) + 29999LL * PropertyRentRules::DAY);
	const auto results = Results();
	ASSERT_EQ(results.size(), 1u);
	EXPECT_TRUE(results[0].result);
	EXPECT_EQ(results[0].newExpiration, due);
	EXPECT_EQ(results[0].remainingMoney, 0);
}

// Short of the rent: result false (the plaque's "not enough coins"), nothing taken or changed
TEST_F(PropertyRenewTests, APlayerWhoCantPayIsRefused) {
	const auto due = static_cast<int64_t>(std::time(nullptr)) + PropertyRentRules::DAY;
	db->rents[property->GetId()] = { 1, due };
	SetCoins(*player, 0);

	property->OnRenewProperty(*player);
	EXPECT_EQ(Coins(*player), 0);
	EXPECT_EQ(db->rents.at(property->GetId()).second, due);
	const auto results = Results();
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].target, PLAQUE);
	EXPECT_FALSE(results[0].result);
	EXPECT_EQ(results[0].remainingMoney, 0);
}

// Only the owner renews
TEST_F(PropertyRenewTests, OthersCantRenew) {
	auto& other = Join(PLAYER_ID + 1, 0);
	SetCoins(other, 10);
	property->OnRenewProperty(other);
	EXPECT_EQ(Coins(other), 10);
	EXPECT_TRUE(Results().empty());
}

// Rent off: free, the due date stays
TEST_F(PropertyRenewTests, RentOffRenewingIsFree) {
	SetRent(false);
	SetCoins(*player, 3);
	property->OnRenewProperty(*player);
	EXPECT_EQ(Coins(*player), 3);
	const auto results = Results();
	ASSERT_EQ(results.size(), 1u);
	EXPECT_TRUE(results[0].result);
	EXPECT_EQ(results[0].remainingMoney, 3);
}

// Saved and loaded: the next instance of the Headspace loads the claim
TEST_F(HeadspaceOwnershipTests, ClaimRoundTrips) {
	SetTemplateType(3);
	auto& player = Join(PLAYER_ID, 0);
	auto* property = MakePlaque();
	property->OnPlayerArriving(player);
	const auto id = property->GetId();

	property = MakePlaque();
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(property->GetId(), id);
	EXPECT_EQ(property->GetPrivacyOption(), PropertyPrivacyOption::Private);
	// Already owned: arriving claims nothing more
	property->OnPlayerArriving(player);
	EXPECT_EQ(db->properties.size(), 1u);
}

// Someone on another player's clone claims nothing
TEST_F(HeadspaceOwnershipTests, OtherClonesClaimNothing) {
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& visitor = Join(PLAYER_ID, 42);
	property->OnPlayerArriving(visitor);
	EXPECT_EQ(property->GetOwnerId(), LWOOBJID_EMPTY);
	EXPECT_TRUE(db->properties.empty());
}

// A normal property is still rented from its vendor
TEST_F(HeadspaceOwnershipTests, NormalPropertiesAreNotClaimedOnEntry) {
	SetTemplateType(0);
	auto* const property = MakePlaque();
	EXPECT_FALSE(property->IsHeadspace());
	auto& player = Join(PLAYER_ID, 0);
	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), LWOOBJID_EMPTY);
	EXPECT_TRUE(db->properties.empty());
}

// Rent on: the claim pays the template's minimumPrice (1) and the next rent is due rentDuration x durationType later
// (29999 periods of durationType 1, which the rent system reads as days)
TEST_F(HeadspaceOwnershipTests, TheClaimPaysTheTemplatesFirstRent) {
	SetRent(true);
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 10);

	const auto before = static_cast<int64_t>(std::time(nullptr));
	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(Coins(player), 9);
	ASSERT_EQ(db->rents.count(property->GetId()), 1u);
	const auto [paid, due] = db->rents.at(property->GetId());
	EXPECT_EQ(paid, 1);
	EXPECT_GE(due, before + 29999LL * PropertyRentRules::DAY);
	EXPECT_LE(due, static_cast<int64_t>(std::time(nullptr)) + 29999LL * PropertyRentRules::DAY);
}

// Rent on and no coins: nothing is claimed or taken
TEST_F(HeadspaceOwnershipTests, APlayerWhoCantPayClaimsNothing) {
	SetRent(true);
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 0);

	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), LWOOBJID_EMPTY);
	EXPECT_TRUE(db->properties.empty());
	EXPECT_TRUE(db->rents.empty());
	EXPECT_EQ(Coins(player), 0);

	// With the coins, the next entry claims it
	SetCoins(player, 1);
	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(Coins(player), 0);
}

// Rent off: every property is free, so is the claim
TEST_F(HeadspaceOwnershipTests, RentOffTheClaimIsFree) {
	SetRent(false);
	SetTemplateType(3);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 0);

	property->OnPlayerArriving(player);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(Coins(player), 0);
	EXPECT_TRUE(db->rents.empty());
}

// Renting a normal property at its vendor pays the first rent then, as a Headspace claim does
class PropertyRentalTests : public HeadspaceOwnershipTests {
protected:
	static constexpr LWOOBJID VENDOR = 0x0000400000112233LL;
	std::unique_ptr<Entity> vendorEntity;
	PropertyVendorComponent* vendor{};

	void SetUp() override {
		HeadspaceOwnershipTests::SetUp();
		info.lot = 9628;
		vendorEntity = std::make_unique<Entity>(VENDOR, info);
		vendor = vendorEntity->AddComponent<PropertyVendorComponent>(-1);
	}

	void TearDown() override {
		vendorEntity.reset();
		HeadspaceOwnershipTests::TearDown();
	}
};

TEST_F(PropertyRentalTests, TheFirstRentIsPaidAtTheVendor) {
	SetRent(true);
	SetTemplateType(0);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 5);

	Server().ClearSentPackets();
	vendor->OnBuyFromVendor(&player, true, 0, 1);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_EQ(Coins(player), 4);
	ASSERT_EQ(db->rents.count(property->GetId()), 1u);
	EXPECT_EQ(db->rents.at(property->GetId()).first, 1);
	const auto responses = SentGameMessages<GameMessages::PropertyRentalResponse>(Server().GetSentPackets());
	ASSERT_EQ(responses.size(), 1u);
	EXPECT_EQ(responses[0].code, 0u);
	// rentdue: the new due date
	EXPECT_EQ(responses[0].rentdue, db->rents.at(property->GetId()).second);
}

// Short of the first rent: code 6, which the vendor shows as "you failed to rent" and UGG_PROPRENT_You_cant_afford_it:
// clone u32 0, code u32 6, property u64 0, rent due i64 0
TEST_F(PropertyRentalTests, APlayerWhoCantPayIsToldAtTheVendor) {
	SetRent(true);
	SetTemplateType(0);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 0);

	const auto packets = Capture([&] { vendor->OnBuyFromVendor(&player, true, 0, 1); });
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 33 22 11 00 00 40 00 00 ee 02 "
		"00 00 00 00 06 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00", 336), FromCapture(packets[0]));
	EXPECT_EQ(property->GetOwnerId(), LWOOBJID_EMPTY);
	EXPECT_TRUE(db->properties.empty());
	EXPECT_EQ(Coins(player), 0);
}

// Rent off: renting is free, as before
TEST_F(PropertyRentalTests, RentOffRentingIsFree) {
	SetRent(false);
	SetTemplateType(0);
	auto* const property = MakePlaque();
	auto& player = Join(PLAYER_ID, 0);
	SetCoins(player, 0);

	vendor->OnBuyFromVendor(&player, true, 0, 1);
	EXPECT_EQ(property->GetOwnerId(), PLAYER_ID);
	EXPECT_TRUE(db->rents.empty());
}

// The lease (rent on): warnings before the due date, the expiry at it, the disabled property and its models going back
class PropertyLeaseTests : public HeadspaceOwnershipTests {
protected:
	PropertyManagementComponent* property{};
	Entity* owner{};

	void SetUp() override {
		HeadspaceOwnershipTests::SetUp();
		SetRent(true);
		SetTemplateType(3);
		property = MakePlaque();
		owner = &Join(PLAYER_ID, 0);
		SetCoins(*owner, 1);
		property->OnPlayerArriving(*owner);
		ASSERT_EQ(property->GetOwnerId(), PLAYER_ID);
		// The fixture's name for its world's property
		for (auto& [key, info] : db->properties) info.name = "Home";
		SetCoins(*owner, 0);
		// The claim's receipt
		db->mail.clear();
		Server().ClearSentPackets();
	}

	void TearDown() override {
		Game::config->SetDatabaseValues({ { "property_rent_return_models", "1" } }, {});
		HeadspaceOwnershipTests::TearDown();
	}

	static int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }
	void SetDue(const int64_t due) { db->rents[property->GetId()] = { 1, due }; }
	std::vector<GameMessages::DisplayTooltip> Tooltips() { return SentGameMessages<GameMessages::DisplayTooltip>(Server().GetSentPackets()); }
	static std::string Param(const GameMessages::DisplayTooltip& tooltip, const std::u16string& key) {
		const auto it = tooltip.localizeParams.find(key);
		return it == tooltip.localizeParams.end() || !it->second ? "" : it->second->GetValueAsString();
	}

	IPropertyContents::Model PlacedModel(const LWOOBJID id, const LOT lot, const LWOOBJID placedBy = LWOOBJID_EMPTY) {
		IPropertyContents::Model model;
		model.id = id;
		model.lot = lot;
		model.ugcId = lot == BrickByBrick::MODEL_OBJECT_LOT ? 0x7777 : 0;
		model.behaviors = { 11, 0, 0, 0, 0 };
		model.placedBy = placedBy;
		return model;
	}
};

// The notices are DisplayTooltips the client localizes: bIsPropertyTooltip, bShow, bTranslate, 5 seconds, the key as
// strText. UGG_PM_RENEW_NOT_ENOUGH_COINS has no parameters
TEST_F(PropertyLeaseTests, NoticesAreTranslatedPropertyTooltips) {
	const auto packets = Capture([&] { GameMessages::DisplayTooltip::PropertyNotice(owner->GetObjectID(), "UGG_PM_RENEW_NOT_ENOUGH_COINS", {}).Send(owner->GetSystemAddress()); });
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 39 02 "
		"1e 20 4c 00 00 00 00 00 00 00 00 00 00 00 00 00 00 74 00 00 01 54 01 1c 01 1c 01 7c 01 40 01 34 01 7c 01 48 01 "
		"14 01 38 01 14 01 5c 01 7c 01 38 01 3c 01 50 01 7c 01 14 01 38 01 3c 01 54 01 1c 01 20 01 7c 01 0c 01 3c 01 24 "
		"01 38 01 4c 00", 144 + 630), FromCapture(packets[0]));
}

// Before the due date: UGG_PM_EXPIRE_WARNING with PropertyName, TemplateName and TimeAmount, once a step
TEST_F(PropertyLeaseTests, WarningsBeforeTheDueDate) {
	SetDue(Now() + 2 * PropertyRentRules::HOUR - 60);
	PropertyRent::CheckOwner(*owner);
	auto tooltips = Tooltips();
	ASSERT_EQ(tooltips.size(), 1u);
	EXPECT_EQ(tooltips[0].text, u"UGG_PM_EXPIRE_WARNING");
	EXPECT_TRUE(tooltips[0].translate);
	EXPECT_TRUE(tooltips[0].isPropertyTooltip);
	EXPECT_TRUE(tooltips[0].show);
	EXPECT_EQ(tooltips[0].time, 5000);
	EXPECT_EQ(Param(tooltips[0], u"PropertyName"), "Home");
	EXPECT_EQ(Param(tooltips[0], u"TemplateName"), "Test World");
	EXPECT_EQ(Param(tooltips[0], u"TimeAmount"), "2 hours");

	// The same step again: nothing
	Server().ClearSentPackets();
	PropertyRent::CheckOwner(*owner);
	EXPECT_TRUE(Tooltips().empty());
	// The next step
	SetDue(Now() + PropertyRentRules::HOUR - 60);
	PropertyRent::CheckOwner(*owner);
	tooltips = Tooltips();
	ASSERT_EQ(tooltips.size(), 1u);
	EXPECT_EQ(Param(tooltips[0], u"TimeAmount"), "1 hour");
	// More than a week out: nothing, and nothing is charged
	Server().ClearSentPackets();
	SetDue(Now() + 8 * PropertyRentRules::DAY);
	PropertyRent::CheckOwner(*owner);
	EXPECT_TRUE(Tooltips().empty());
	EXPECT_EQ(Coins(*owner), 0);
}

// At the due date: private, the expired mail and the owner told, once
TEST_F(PropertyLeaseTests, TheLeaseExpiresAtTheDueDate) {
	const auto due = Now() - 10;
	SetDue(due);
	PropertyRent::CheckOwner(*owner);
	EXPECT_EQ(db->expired.at(property->GetId()), due);
	EXPECT_EQ(db->properties.begin()->second.privacyOption, static_cast<int32_t>(PropertyPrivacyOption::Private));
	ASSERT_EQ(db->mail.size(), 1u);
	EXPECT_EQ(db->mail[0].senderUsername, "%[MAIL_INTERNAL_PROPERTY_MANAGER]");
	EXPECT_EQ(db->mail[0].subject, "%[UGG_PM_MAIL_PROPERTY_EXPIRED_SUBJECT]");
	EXPECT_EQ(db->mail[0].body, "Your Property Home in Test World has expired. Other players cannot visit your Property. "
		"Please go to this Property, interact with your Property Console and click \"Pay Rent\".");
	EXPECT_EQ(db->mail[0].receiverId, PLAYER_ID);
	const auto tooltips = Tooltips();
	ASSERT_EQ(tooltips.size(), 2u);
	EXPECT_EQ(tooltips[0].text, u"UGG_PM_PROPERTY_JUST_EXPIRED");
	EXPECT_EQ(Param(tooltips[0], u"propertyName"), "Home");
	EXPECT_EQ(Param(tooltips[0], u"templateName"), "Test World");
	// No coins for the next term
	EXPECT_EQ(tooltips[1].text, u"UGG_PM_RENEW_NOT_ENOUGH_COINS");
	EXPECT_EQ(tooltips[1].localizeParams.begin(), tooltips[1].localizeParams.end());

	// Once
	Server().ClearSentPackets();
	PropertyRent::CheckOwner(*owner);
	EXPECT_EQ(db->mail.size(), 1u);
	EXPECT_TRUE(Tooltips().empty());
}

// While expired: no editing (the owner is told why), it stays private; a Renew starts a new term from now and
// enables it again
TEST_F(PropertyLeaseTests, AnExpiredPropertyIsDisabledUntilRenewed) {
	SetDue(Now() - 10 * PropertyRentRules::DAY);
	property->CheckLease();
	EXPECT_TRUE(property->IsLeaseExpired());
	EXPECT_FALSE(property->CanBuild(*owner));

	Server().ClearSentPackets();
	EXPECT_TRUE(property->RefuseExpiredEdit(*owner));
	auto tooltips = Tooltips();
	ASSERT_EQ(tooltips.size(), 1u);
	EXPECT_EQ(tooltips[0].text, u"PRECONDITION_CANT_EDIT_PROPERTY_EXPIRED");
	EXPECT_TRUE(tooltips[0].translate);

	property->SetPrivacyOption(PropertyPrivacyOption::Public);
	EXPECT_EQ(property->GetPrivacyOption(), PropertyPrivacyOption::Private);

	SetCoins(*owner, 5);
	const auto before = Now();
	property->OnRenewProperty(*owner);
	EXPECT_EQ(Coins(*owner), 4);
	EXPECT_FALSE(property->IsLeaseExpired());
	EXPECT_TRUE(property->CanBuild(*owner));
	EXPECT_FALSE(property->RefuseExpiredEdit(*owner));
	// No back rent: one term from now
	EXPECT_GE(db->rents.at(property->GetId()).second, before + 29999LL * PropertyRentRules::DAY);
	EXPECT_FALSE(db->expired.contains(property->GetId()));
}

// A property world that loads expired mails each model back to its placer (the owner for older ones) and spawns none
TEST_F(PropertyLeaseTests, ModelsGoBackByMailAtExpiry) {
	SetDue(Now() - 10);
	db->characterClones[PLAYER_ID + 5] = 9;
	db->models = { PlacedModel(0x9001, BrickByBrick::MODEL_OBJECT_LOT), PlacedModel(0x9002, 4000, PLAYER_ID + 5) };

	property = MakePlaque();
	EXPECT_TRUE(property->IsLeaseExpired());
	EXPECT_TRUE(db->models.empty());
	EXPECT_TRUE(property->GetModels().empty());
	ASSERT_EQ(db->mail.size(), 2u);
	// A brick built model as its model item, with its blueprint and behaviors
	EXPECT_EQ(db->mail[0].receiverId, PLAYER_ID);
	EXPECT_EQ(db->mail[0].body, "%[MAIL_INTERNAL_PROPERTY_EXPIRED_RETURNING_MODEL]");
	EXPECT_EQ(db->mail[0].itemLOT, BrickByBrick::MODEL_ITEM_LOT);
	EXPECT_EQ(db->mail[0].itemCount, 1);
	EXPECT_EQ(db->mail[0].itemSubkey, 0x9001);
	LwoNameValue config;
	config.InsertLines(db->mail[0].itemConfig);
	ASSERT_NE(config.find(u"blueprintid"), config.end());
	EXPECT_EQ(config.find(u"blueprintid")->second->GetValueAsString(), std::to_string(0x7777));
	ASSERT_NE(config.find(u"userModelBehaviors"), config.end());
	EXPECT_EQ(config.find(u"userModelBehaviors")->second->GetValueAsString(), "11,0,0,0,0");
	// Another player's model goes back to them
	EXPECT_EQ(db->mail[1].receiverId, PLAYER_ID + 5);
	EXPECT_EQ(db->mail[1].itemLOT, 4000);
	EXPECT_EQ(db->mail[1].itemSubkey, LWOOBJID_EMPTY);
}

// property_rent_return_models=0: the models stay
TEST_F(PropertyLeaseTests, ReturningModelsCanBeTurnedOff) {
	Game::config->SetDatabaseValues({ { "property_rent_enabled", "1" }, { "property_rent_return_models", "0" } }, {});
	SetDue(Now() - 10);
	db->models = { PlacedModel(0x9001, 4000) };
	property->CheckLease();
	EXPECT_TRUE(property->IsLeaseExpired());
	EXPECT_EQ(db->models.size(), 1u);
	EXPECT_TRUE(db->mail.empty());
}

// Rent off: nothing expires, warns or goes back
TEST_F(PropertyLeaseTests, RentOffChangesNothing) {
	SetRent(false);
	SetDue(Now() - 10);
	db->models = { PlacedModel(0x9001, 4000) };
	PropertyRent::CheckOwner(*owner);
	property->CheckLease();
	EXPECT_FALSE(property->IsLeaseExpired());
	EXPECT_TRUE(property->CanBuild(*owner));
	EXPECT_EQ(db->models.size(), 1u);
	EXPECT_TRUE(db->mail.empty());
	EXPECT_TRUE(Tooltips().empty());
}

// A property's models at load: only brick built ones (LOT 14) get their blueprint, so only they load UGC files; a
// premade model is its own LOT without one (the client draws its own NIF), even when its row has a ugc id
TEST_F(PropertyLeaseTests, OnlyBrickBuiltModelsLoadWithABlueprint) {
	// Spawning the models reads these
	CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
	SetDue(Now() + 100000);
	auto premade = PlacedModel(0x9002, 4000);
	premade.ugcId = 0x5555;
	db->models = { PlacedModel(0x9001, BrickByBrick::MODEL_OBJECT_LOT), premade };

	property = MakePlaque();
	EXPECT_FALSE(property->IsLeaseExpired());
	std::map<LOT, Entity*> loaded;
	for (const auto& [objectId, spawnerId] : property->GetModels()) {
		auto* const model = Game::entityManager->GetEntity(objectId);
		ASSERT_NE(model, nullptr);
		loaded[model->GetLOT()] = model;
	}
	ASSERT_EQ(loaded.size(), 2u);
	ASSERT_TRUE(loaded.contains(BrickByBrick::MODEL_OBJECT_LOT));
	ASSERT_TRUE(loaded.contains(4000));
	EXPECT_EQ(loaded[BrickByBrick::MODEL_OBJECT_LOT]->GetVar<LWOOBJID>(u"blueprintid"), 0x7777);
	EXPECT_FALSE(loaded[4000]->HasVar(u"blueprintid"));
}
