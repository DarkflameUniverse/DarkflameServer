/**
 * Behaviors, server traffic, the migration history and the AI suggestions of the dashboard on SQLite alone, against the
 * database the environment in ChatHistorySqliteTests.cpp creates and migrates.
 */
#include <gtest/gtest.h>

#include <memory>

#include "eGameMasterLevel.h"
#include "SQLiteDatabase.h"

namespace {
	constexpr LWOOBJID OWNER = 1152921510000400001;
	constexpr LWOOBJID BEHAVIOR = 1152921510000400101;

	class AdminSqlite : public ::testing::Test {
	protected:
		static inline std::unique_ptr<SQLiteDatabase> db;

		static void SetUpTestSuite() {
			db = std::make_unique<SQLiteDatabase>();
			db->Connect();
			db->InsertNewAccount("adminOwner", "$2a$12$hash", eGameMasterLevel::CIVILIAN);
			db->InsertNewCharacter(ICharInfo::Info{ "AdminOwner", "", OWNER, db->GetAccountInfo("adminOwner")->id, false, 0, static_cast<ePermissionMap>(0) });
		}

		static void TearDownTestSuite() {
			if (db) db->Destroy("AdminSqliteTests");
			db.reset();
		}
	};

	IServerTraffic::TrafficMinute Minute(const int64_t time, const std::string& server, const uint64_t packets, const uint32_t p95) {
		IServerTraffic::TrafficMinute m;
		m.time = time;
		m.server = server;
		m.packetsIn = packets;
		m.packetsOut = packets * 2;
		m.bytesIn = packets * 10;
		m.bytesOut = packets * 20;
		m.resends = 1;
		m.httpRequests = 4;
		m.http4xx = 1;
		m.http5xx = 0;
		m.httpBytesOut = 500;
		m.latencyP50Us = 100;
		m.latencyP95Us = p95;
		m.latencyP99Us = p95 * 2;
		return m;
	}
}

TEST_F(AdminSqlite, BehaviorIsAddedReplacedAndRemoved) {
	EXPECT_TRUE(db->GetBehavior(BEHAVIOR).empty());
	db->AddBehavior({ BEHAVIOR, OWNER, "<xml>first</xml>" });
	EXPECT_EQ(db->GetBehavior(BEHAVIOR), "<xml>first</xml>");
	db->AddBehavior({ BEHAVIOR, OWNER, "<xml>second</xml>" });
	EXPECT_EQ(db->GetBehavior(BEHAVIOR), "<xml>second</xml>") << "adding an existing behavior replaces its content";
	db->RemoveBehavior(BEHAVIOR);
	EXPECT_TRUE(db->GetBehavior(BEHAVIOR).empty());
}

TEST_F(AdminSqlite, TrafficMinutesAreBucketedAndPruned) {
	constexpr int64_t T = 4000000000;
	db->InsertTrafficMinutes({});
	db->InsertTrafficMinutes({ Minute(T, "world:1000:1", 10, 50), Minute(T + 60, "world:1000:1", 20, 90), Minute(T + 600, "world:1000:1", 5, 10), Minute(T, "auth", 1, 1) });

	// One minute per bucket: all of them
	const auto minutes = db->GetTrafficMinutes(T, T + 600, 60);
	ASSERT_EQ(minutes.size(), 4u);
	EXPECT_EQ(minutes[0].server, "auth") << "ordered by time, then server";
	EXPECT_EQ(minutes[1].server, "world:1000:1");
	EXPECT_EQ(minutes[1].packetsIn, 10u);
	EXPECT_EQ(minutes[1].packetsOut, 20u);
	EXPECT_EQ(minutes[1].bytesOut, 200u);
	EXPECT_EQ(minutes[1].httpRequests, 4u);
	EXPECT_EQ(minutes[1].http4xx, 1u);
	EXPECT_EQ(minutes[1].httpBytesOut, 500u);

	// Ten minutes per bucket: sums, the worst p95 and p99, the average p50
	const auto bucket = db->GetTrafficMinutes(T, T + 599, 600);
	ASSERT_EQ(bucket.size(), 2u);
	const auto& world = bucket[1];
	EXPECT_EQ(world.server, "world:1000:1");
	EXPECT_EQ(world.time, T / 600 * 600);
	EXPECT_EQ(world.packetsIn, 30u);
	EXPECT_EQ(world.resends, 2u);
	EXPECT_EQ(world.latencyP50Us, 100u);
	EXPECT_EQ(world.latencyP95Us, 90u);
	EXPECT_EQ(world.latencyP99Us, 180u);

	// A minute written again replaces the one at that time
	db->InsertTrafficMinutes({ Minute(T, "auth", 99, 1) });
	EXPECT_EQ(db->GetTrafficMinutes(T, T, 60)[0].packetsIn, 99u);

	EXPECT_EQ(db->PruneTrafficMinutes(T + 61), 3u);
	EXPECT_EQ(db->GetTrafficMinutes(T, T + 600, 60).size(), 1u);
	EXPECT_EQ(db->PruneTrafficMinutes(T + 601), 1u);
}

TEST_F(AdminSqlite, MigrationsAreRecordedOnce) {
	db->CreateMigrationHistoryTable(); // already there: no harm
	EXPECT_FALSE(db->IsMigrationRun("dev/AdminSqliteTests_not_a_migration.sql"));
	db->InsertMigration("dev/AdminSqliteTests_not_a_migration.sql");
	EXPECT_TRUE(db->IsMigrationRun("dev/AdminSqliteTests_not_a_migration.sql"));
}

TEST_F(AdminSqlite, AiSuggestionsAreFoundByFingerprint) {
	IAiSuggestions::AiSuggestion s;
	s.kind = "name";
	s.itemId = 4242;
	s.fingerprint = "abc";
	s.requestedById = 7;
	s.requestedBy = "staff";
	s.createdAt = 3000000000;
	s.model = "model-x";
	s.inputTokens = 100;
	s.outputTokens = 20;
	s.suggestion = R"({"approve":true})";
	s.context = R"({"name":"x"})";
	const auto firstId = db->InsertAiSuggestion(s);
	EXPECT_GT(firstId, 0u);

	// A failed one with the same fingerprint is never the answer to reuse
	auto failed = s;
	failed.status = IAiSuggestions::eAiStatus::FAILED;
	failed.suggestion.clear();
	failed.error = "network";
	failed.createdAt = 3000000100;
	const auto failedId = db->InsertAiSuggestion(failed);
	EXPECT_GT(failedId, firstId);

	const auto found = db->FindAiSuggestion("name", 4242, "abc");
	ASSERT_TRUE(found.has_value());
	EXPECT_EQ(found->id, firstId);
	EXPECT_EQ(found->suggestion, R"({"approve":true})");
	EXPECT_EQ(found->requestedBy, "staff");
	EXPECT_EQ(found->requestedById, 7u);
	EXPECT_EQ(found->model, "model-x");
	EXPECT_EQ(found->inputTokens, 100u);
	EXPECT_EQ(found->context, R"({"name":"x"})");
	EXPECT_FALSE(db->FindAiSuggestion("name", 4242, "other").has_value());
	EXPECT_FALSE(db->FindAiSuggestion("pet_name", 4242, "abc").has_value());

	// Newest first, any status, cut to the limit
	const auto list = db->GetAiSuggestions("name", 4242, 10);
	ASSERT_EQ(list.size(), 2u);
	EXPECT_EQ(list[0].id, failedId);
	EXPECT_EQ(list[0].status, IAiSuggestions::eAiStatus::FAILED);
	EXPECT_EQ(list[0].error, "network");
	EXPECT_EQ(db->GetAiSuggestions("name", 4242, 1).size(), 1u);

	// Usage counts every status from the time on
	const auto all = db->GetAiUsageSince(3000000000);
	EXPECT_EQ(all.requests, 2u);
	EXPECT_EQ(all.inputTokens, 200u);
	EXPECT_EQ(all.outputTokens, 40u);
	EXPECT_EQ(db->GetAiUsageSince(3000000050).requests, 1u);
	EXPECT_EQ(db->GetAiUsageSince(3000000200).requests, 0u);
	EXPECT_FALSE(db->GetEconomyFlagRow(987654321).has_value());
}
