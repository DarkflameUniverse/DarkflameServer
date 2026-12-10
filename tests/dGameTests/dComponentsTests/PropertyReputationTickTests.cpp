// What a property world's reputation tick gives the property: who counts as a visitor, the points per minute, the
// caps and the rows written for the visitors' time (PropertyReputationRules has the rules; this is the world around them).
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include <chrono>
#include <map>
#include <set>
#include <tuple>

#include "CDClientDatabase.h"
#include "Character.h"
#include "ControllablePhysicsComponent.h"
#include "Database.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PlayerManager.h"
#include "PropertyManagementComponent.h"
#include "User.h"
#include "eGameMasterLevel.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	struct Row {
		LWOOBJID propertyId{};
		uint32_t accountId{};
		uint32_t day{};
		int64_t points{};
		int64_t seconds{};
		bool operator==(const Row&) const = default;
	};

	class ReputationDatabase : public TestSQLDatabase {
	public:
		static constexpr LWOOBJID PROPERTY = 0x1000000000000777LL;
		static constexpr LWOOBJID OWNER_CHARACTER = 0x1000000000000001LL;
		std::map<std::string, IAccounts::Info> accounts;
		std::vector<IModeration::LinkedAccount> linked;
		std::vector<Row> rows;
		std::map<uint32_t, IPropertyReputation::VisitorHistory> history;
		int64_t onDay = 0;
		uint32_t reloads = 0;

		std::optional<IAccounts::Info> GetAccountInfo(const std::string_view username) override {
			const auto it = accounts.find(std::string(username));
			if (it == accounts.end()) return std::nullopt;
			return it->second;
		}
		std::optional<IProperty::Info> GetPropertyInfo(const LWOMAPID, const LWOCLONEID) override { return Property(); }
		std::optional<IProperty::Info> GetPropertyInfo(const LWOOBJID id) override {
			++reloads;
			if (id != PROPERTY) return std::nullopt;
			return Property();
		}
		std::optional<ICharInfo::Info> GetCharacterInfo(const LWOOBJID id) override {
			if (id != OWNER_CHARACTER) return std::nullopt;
			ICharInfo::Info info;
			info.id = id;
			info.accountId = accounts.at("owner").id;
			return info;
		}
		std::vector<IModeration::LinkedAccount> GetLinkedAccounts(uint32_t) override { return linked; }
		IPropertyReputation::VisitorHistory GetPropertyVisitorHistory(LWOOBJID, uint32_t accountId, uint32_t, uint32_t) override {
			const auto it = history.find(accountId);
			return it == history.end() ? IPropertyReputation::VisitorHistory{} : it->second;
		}
		int64_t GetPropertyReputationOnDay(LWOOBJID, uint32_t) override { return onDay; }
		void AddPropertyReputation(LWOOBJID propertyId, uint32_t accountId, uint32_t day, int64_t points, int64_t seconds) override {
			rows.push_back({ propertyId, accountId, day, points, seconds });
		}

		static IProperty::Info Property() {
			IProperty::Info info;
			info.id = PROPERTY;
			info.ownerId = OWNER_CHARACTER;
			info.cloneId = 0;
			return info;
		}
	};

	std::chrono::steady_clock::time_point Minute(const int n) {
		return std::chrono::steady_clock::time_point{} + std::chrono::hours(1) + std::chrono::seconds(60) * n;
	}
}

class PropertyReputationTickTests : public GameDependenciesTest {
protected:
	struct Visitor {
		std::unique_ptr<User> user;
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
		ControllablePhysicsComponent* physics{};
	};

	ReputationDatabase* db{};
	std::unique_ptr<Entity> plaque;
	PropertyManagementComponent* property{};
	std::vector<std::unique_ptr<Visitor>> visitors;
	uint32_t today{};
	LWOOBJID nextId = 0x1000000000001000LL;

	void SetUp() override {
		SetUpDependencies();
		db = new ReputationDatabase();
		Database::_setDatabase(db);
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		CDClientDatabase::ExecuteDML("INSERT INTO PropertyTemplate VALUES (1, 1, 'x', 'spawn', 0, 0, 0, 1);");
		db->accounts["owner"] = { .id = 1 };
		Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" } }, {});
		info.lot = 3315;
		plaque = std::make_unique<Entity>(0x0000400000000007LL, info);
		property = plaque->AddComponent<PropertyManagementComponent>(-1);
		today = static_cast<uint32_t>(std::time(nullptr) / (24 * 60 * 60));
	}

	void TearDown() override {
		for (auto& visitor : visitors) Leave(*visitor);
		visitors.clear();
		plaque.reset();
		TearDownDependencies();
	}

	Visitor& Join(const std::string& name, const uint32_t accountId, const eGameMasterLevel gm = eGameMasterLevel::CIVILIAN) {
		db->accounts[name] = { .id = accountId, .maxGmLevel = gm };
		auto& visitor = *visitors.emplace_back(std::make_unique<Visitor>());
		info.lot = 1;
		visitor.user = std::make_unique<User>(ClientAddress(), name, "key");
		visitor.character = std::make_unique<Character>(nextId++, visitor.user.get());
		visitor.entity = std::make_unique<Entity>(visitor.character->GetObjectID(), info);
		visitor.entity->SetCharacter(visitor.character.get());
		visitor.physics = visitor.entity->AddComponent<ControllablePhysicsComponent>(-1);
		PlayerManager::AddPlayer(visitor.entity.get());
		return visitor;
	}

	void Leave(Visitor& visitor) {
		if (!visitor.entity) return;
		PlayerManager::RemovePlayer(visitor.entity.get());
		visitor.entity->SetCharacter(nullptr);
		visitor.entity.reset();
	}

	// Every visitor walks the same distance, so each minute counts as active
	void Walk(const float x) {
		for (auto& visitor : visitors) if (visitor->entity) visitor->entity->SetPosition(NiPoint3(x, 0.0f, 0.0f));
	}

	std::vector<Row> Rows() const { return db->rows; }
};

// The first tick only finds the visitors; a minute later each active one gives the property reputationPerMinute (1 here)
TEST_F(PropertyReputationTickTests, ActiveVisitorGivesAPointAMinute) {
	auto& visitor = Join("visitor", 2);
	property->TickReputation(Minute(0));
	EXPECT_TRUE(db->rows.empty());
	EXPECT_EQ(property->GetReputation(), 0u);

	Walk(10.0f);
	property->TickReputation(Minute(1));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0], (Row{ ReputationDatabase::PROPERTY, 2, today, 1, 60 }));
	EXPECT_EQ(property->GetReputation(), 1u);

	Walk(20.0f);
	property->TickReputation(Minute(2));
	ASSERT_EQ(db->rows.size(), 2u);
	EXPECT_EQ(db->rows[1], (Row{ ReputationDatabase::PROPERTY, 2, today, 1, 60 }));
	EXPECT_EQ(property->GetReputation(), 2u);
	(void)visitor;
}

// A tick less than a minute after the last does nothing
TEST_F(PropertyReputationTickTests, TicksAreAMinuteApart) {
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(0) + std::chrono::seconds(59));
	EXPECT_TRUE(db->rows.empty());
	property->TickReputation(Minute(1));
	EXPECT_EQ(db->rows.size(), 1u);
}

// The owner's account (any of its characters), accounts linked to it and staff give nothing
TEST_F(PropertyReputationTickTests, OwnerLinkedAndStaffAreIgnored) {
	db->accounts["owner"] = { .id = 1 };
	db->linked.push_back({ .accountId = 3 });
	Join("owner", 1);
	Join("linked", 3);
	Join("staff", 4, eGameMasterLevel::DEVELOPER);
	Join("noaccount", 0);
	auto& other = Join("other", 5);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0].accountId, 5u);
	EXPECT_EQ(property->GetReputation(), 1u);
	(void)other;
}

TEST_F(PropertyReputationTickTests, StaffAndLinkedCountWhenNotIgnored) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_ignore_staff", "0" }, { "property_reputation_ignore_linked", "0" } }, {});
	db->linked.push_back({ .accountId = 3 });
	Join("linked", 3);
	Join("staff", 4, eGameMasterLevel::DEVELOPER);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	std::set<uint32_t> accounts;
	for (const auto& row : db->rows) accounts.insert(row.accountId);
	EXPECT_EQ(accounts, (std::set<uint32_t>{ 3, 4 }));
	EXPECT_EQ(property->GetReputation(), 2u);
}

// One visitor per account, however many of its characters are here: the first one counts
TEST_F(PropertyReputationTickTests, OneVisitorPerAccount) {
	Join("twin", 6);
	db->accounts["twin2"] = { .id = 6 };
	Join("twin2", 6);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0].points, 1);
	EXPECT_EQ(property->GetReputation(), 1u);
}

// A visitor who stands still earns nothing, and their time is written (with no points) when they leave
TEST_F(PropertyReputationTickTests, IdleVisitorsEarnNothingButTheirTimeIsKept) {
	auto& visitor = Join("idle", 7);
	property->TickReputation(Minute(0));
	property->TickReputation(Minute(1));
	property->TickReputation(Minute(2));
	EXPECT_TRUE(db->rows.empty());
	EXPECT_EQ(property->GetReputation(), 0u);
	Leave(visitor);
	property->TickReputation(Minute(3));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0], (Row{ ReputationDatabase::PROPERTY, 7, today, 0, 120 }));
	// and nothing more once they are gone
	property->TickReputation(Minute(4));
	EXPECT_EQ(db->rows.size(), 1u);
}

TEST_F(PropertyReputationTickTests, IdleVisitorsEarnWhenActivityIsNotRequired) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_require_activity", "0" } }, {});
	Join("idle", 7);
	property->TickReputation(Minute(0));
	property->TickReputation(Minute(1));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0].points, 1);
}

// A visitor's time leaves with the points it already has: the row for the minute they earned carries its seconds
TEST_F(PropertyReputationTickTests, TimeBeforeAPointIsWrittenWithIt) {
	Join("slow", 8);
	property->TickReputation(Minute(0));
	property->TickReputation(Minute(1)); // idle: 60 s pending
	Walk(10.0f);
	property->TickReputation(Minute(2));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0], (Row{ ReputationDatabase::PROPERTY, 8, today, 1, 120 }));
}

// Per visitor and per property daily caps (points over a cap are dropped)
TEST_F(PropertyReputationTickTests, VisitorDailyCap) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_visitor_daily_cap", "2" } }, {});
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	for (int i = 1; i <= 4; i++) {
		Walk(10.0f * i);
		property->TickReputation(Minute(i));
	}
	EXPECT_EQ(property->GetReputation(), 2u);
	int64_t points = 0;
	for (const auto& row : db->rows) points += row.points;
	EXPECT_EQ(points, 2);
	// over the cap the minutes still count as time (no row without points: only written when they leave)
	EXPECT_EQ(db->rows.size(), 2u);
}

TEST_F(PropertyReputationTickTests, PropertyDailyCapCountsWhatThePropertyAlreadyGotToday) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_daily_cap", "5" } }, {});
	db->onDay = 4;
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	for (int i = 1; i <= 3; i++) {
		Walk(10.0f * i);
		property->TickReputation(Minute(i));
	}
	EXPECT_EQ(property->GetReputation(), 1u);
}

// Someone who gave reputation on other recent days earns 1 / (1 + falloff x days) as much; fractions carry over
TEST_F(PropertyReputationTickTests, RepeatVisitorsEarnLess) {
	db->history[2] = { .today = 0, .previousDays = 1 }; // 1 / 1.5 per minute
	Join("again", 2);
	property->TickReputation(Minute(0));
	std::vector<int64_t> gained;
	for (int i = 1; i <= 4; i++) {
		Walk(10.0f * i);
		const auto before = property->GetReputation();
		property->TickReputation(Minute(i));
		gained.push_back(property->GetReputation() - before);
	}
	EXPECT_EQ(gained, (std::vector<int64_t>{ 0, 1, 0, 1 }));
}

TEST_F(PropertyReputationTickTests, WhatTheVisitorGaveTodayCountsAgainstTheirCap) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_visitor_daily_cap", "3" } }, {});
	db->history[2] = { .today = 2, .previousDays = 0 };
	Join("back", 2);
	property->TickReputation(Minute(0));
	for (int i = 1; i <= 3; i++) {
		Walk(10.0f * i);
		property->TickReputation(Minute(i));
	}
	EXPECT_EQ(property->GetReputation(), 1u);
}

TEST_F(PropertyReputationTickTests, MultiplierScalesThePoints) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_multiplier", "2" } }, {});
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0].points, 2);
}

TEST_F(PropertyReputationTickTests, TheVisitMustLastMinVisitSeconds) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "100000" } }, {});
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	EXPECT_TRUE(db->rows.empty());
	EXPECT_EQ(property->GetReputation(), 0u);
}

TEST_F(PropertyReputationTickTests, OffWhenDisabled) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_enabled", "0" } }, {});
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	EXPECT_TRUE(db->rows.empty());
	EXPECT_EQ(property->GetReputation(), 0u);
}

// An unclaimed property has no owner to give reputation to
TEST_F(PropertyReputationTickTests, NothingWithoutAnOwnerOrAPropertyRow) {
	plaque.reset();
	db->accounts["owner"] = { .id = 1 };
	info.lot = 3315;
	plaque = std::make_unique<Entity>(0x0000400000000008LL, info);
	property = plaque->AddComponent<PropertyManagementComponent>(-1);
	property->SetOwnerId(LWOOBJID_EMPTY);
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	EXPECT_TRUE(db->rows.empty());
}

// The owner and linked accounts are read from the database once for a property, not every minute
TEST_F(PropertyReputationTickTests, OwnerIsLoadedOncePerProperty) {
	Join("visitor", 2);
	const auto before = db->reloads;
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1));
	Walk(20.0f);
	property->TickReputation(Minute(2));
	EXPECT_EQ(db->reloads - before, 1u);
}

// A visitor whose character changed (another character of the account) is followed from the start; the one before
// keeps the time spent
TEST_F(PropertyReputationTickTests, ANewCharacterOfTheAccountStartsANewVisit) {
	auto& first = Join("visitor", 2);
	property->TickReputation(Minute(0));
	Walk(10.0f);
	property->TickReputation(Minute(1)); // one point, 60 s
	ASSERT_EQ(db->rows.size(), 1u);
	Leave(first);
	Join("visitor", 2);
	Walk(10.0f);
	property->TickReputation(Minute(2)); // the new character is found again
	EXPECT_EQ(db->rows.size(), 1u);
	Walk(30.0f);
	property->TickReputation(Minute(3));
	EXPECT_EQ(db->rows.size(), 2u);
	EXPECT_EQ(property->GetReputation(), 2u);
}

// The visit cap: a visit earns for at most property_reputation_max_minutes minutes
TEST_F(PropertyReputationTickTests, AVisitEarnsForAtMostMaxMinutes) {
	Game::config->SetDatabaseValues({ { "property_reputation_min_visit", "0" }, { "property_reputation_max_minutes", "2" } }, {});
	Join("visitor", 2);
	property->TickReputation(Minute(0));
	for (int i = 1; i <= 5; i++) {
		Walk(10.0f * i);
		property->TickReputation(Minute(i));
	}
	EXPECT_EQ(property->GetReputation(), 2u);
}

// The component's Run does the minute's work: the first call finds the visitors, a call right after does nothing
TEST_F(PropertyReputationTickTests, RunTicksOnceAMinute) {
	Join("visitor", 2);
	property->Run(0.05f);
	Walk(10.0f);
	property->Run(0.05f);
	EXPECT_TRUE(db->rows.empty());
	// a minute later (the component is told the time)
	property->TickReputation(std::chrono::steady_clock::now() + std::chrono::seconds(61));
	ASSERT_EQ(db->rows.size(), 1u);
	EXPECT_EQ(db->rows[0].points, 1);
}

// Only the property this world is for follows its visitors
TEST_F(PropertyReputationTickTests, OnlyTheWorldsPropertyRuns) {
	info.lot = 3315;
	Entity second(0x0000400000000009LL, info);
	auto* const other = second.AddComponent<PropertyManagementComponent>(-1); // now the world's property
	other->SetOwnerId(0x1000000000000001LL);
	Join("visitor", 2);
	property->Run(0.05f); // the first plaque is not the instance any more
	Walk(10.0f);
	other->Run(0.05f);
	EXPECT_TRUE(db->rows.empty());
	other->TickReputation(std::chrono::steady_clock::now() + std::chrono::seconds(61));
	EXPECT_EQ(property->GetReputation(), 0u);
}
