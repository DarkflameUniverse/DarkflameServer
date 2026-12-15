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

		void SetPropertyRent(const LWOOBJID propertyId, const int64_t amount, const int64_t due) override { rents[propertyId] = { amount, due }; }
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
	// the template's rent as it is: 1 coin each 29999 periods of durationType 1; rent off, so nothing is due
	EXPECT_EQ(sent[0].minPrice, 1);
	EXPECT_EQ(sent[0].rentalPeriod, 29999);
	EXPECT_EQ(sent[0].rentAmount, 1);
	EXPECT_EQ(sent[0].periodType, 1);
	EXPECT_EQ(sent[0].reputationPerMin, 1);
	EXPECT_EQ(sent[0].rentDueDate, 0);
	EXPECT_EQ(sent[0].dueDateOfMonth, 0u);
	EXPECT_TRUE(property->CanBuild(player));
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
		// the rent itself is the same for everyone
		EXPECT_EQ(msg.minPrice, 1);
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
