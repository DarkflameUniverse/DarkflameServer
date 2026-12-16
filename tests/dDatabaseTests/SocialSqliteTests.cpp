/**
 * Friends, the ignore list, leaderboards, persistent object IDs, character names, the master server entry and reward
 * codes on SQLite alone, against the database the environment in ChatHistorySqliteTests.cpp creates and migrates.
 */
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "eGameMasterLevel.h"
#include "SQLiteDatabase.h"

namespace {
	constexpr LWOOBJID ANN = 1152921510000300001;
	constexpr LWOOBJID BEN = 1152921510000300002;
	constexpr LWOOBJID CAL = 1152921510000300003;
	constexpr uint32_t GAME_A = 910001;
	constexpr uint32_t GAME_B = 910002;

	class SocialSqlite : public ::testing::Test {
	protected:
		static inline std::unique_ptr<SQLiteDatabase> db;
		static inline uint32_t accountId = 0;

		static void SetUpTestSuite() {
			db = std::make_unique<SQLiteDatabase>();
			db->Connect();
			db->InsertNewAccount("socialAnn", "$2a$12$hash", eGameMasterLevel::CIVILIAN);
			accountId = db->GetAccountInfo("socialAnn")->id;
			const auto character = [](const std::string& name, const LWOOBJID id) {
				db->InsertNewCharacter(ICharInfo::Info{ name, "", id, accountId, false, 0, static_cast<ePermissionMap>(0) });
			};
			character("SocialAnn", ANN);
			character("SocialBen", BEN);
			character("SocialCal", CAL);
		}

		static void TearDownTestSuite() {
			if (db) db->Destroy("SocialSqliteTests");
			db.reset();
		}
	};

	bool HasFriend(const std::vector<FriendData>& list, const LWOOBJID id) {
		return std::ranges::any_of(list, [id](const FriendData& f) { return f.friendID == id; });
	}
}

TEST_F(SocialSqlite, FriendsAreListedFromBothSides) {
	db->AddFriend(ANN, BEN);
	const auto annList = db->GetFriendsList(ANN);
	const auto benList = db->GetFriendsList(BEN);
	ASSERT_TRUE(HasFriend(annList, BEN));
	ASSERT_TRUE(HasFriend(benList, ANN));
	EXPECT_FALSE(HasFriend(annList, CAL));
	for (const auto& f : annList) {
		if (f.friendID == BEN) {
			EXPECT_EQ(f.friendName, "SocialBen");
			EXPECT_FALSE(f.isBestFriend);
		}
	}
}

TEST_F(SocialSqlite, BestFriendStatusIsFoundFromEitherSide) {
	db->AddFriend(BEN, CAL);
	const auto status = db->GetBestFriendStatus(CAL, BEN);
	ASSERT_TRUE(status.has_value());
	EXPECT_EQ(status->playerCharacterId, BEN);
	EXPECT_EQ(status->friendCharacterId, CAL);
	EXPECT_EQ(status->bestFriendStatus, 0u);

	db->SetBestFriendStatus(CAL, BEN, 3);
	EXPECT_EQ(db->GetBestFriendStatus(BEN, CAL)->bestFriendStatus, 3u);
	for (const auto& f : db->GetFriendsList(BEN)) {
		if (f.friendID == CAL) EXPECT_TRUE(f.isBestFriend);
	}
	// 1 and 2 are a request from one side only
	db->SetBestFriendStatus(BEN, CAL, 2);
	for (const auto& f : db->GetFriendsList(BEN)) {
		if (f.friendID == CAL) EXPECT_FALSE(f.isBestFriend);
	}
}

TEST_F(SocialSqlite, RemovedFriendIsGoneFromBothLists) {
	db->AddFriend(ANN, CAL);
	ASSERT_TRUE(HasFriend(db->GetFriendsList(CAL), ANN));
	db->RemoveFriend(CAL, ANN);
	EXPECT_FALSE(HasFriend(db->GetFriendsList(CAL), ANN));
	EXPECT_FALSE(HasFriend(db->GetFriendsList(ANN), CAL));
	EXPECT_FALSE(db->GetBestFriendStatus(ANN, CAL).has_value());
}

TEST_F(SocialSqlite, IgnoreListAddsOnceAndRemoves) {
	db->AddIgnore(ANN, CAL);
	db->AddIgnore(ANN, CAL); // twice does not duplicate
	auto list = db->GetIgnoreList(ANN);
	ASSERT_EQ(list.size(), 1u);
	EXPECT_EQ(list[0].id, CAL);
	EXPECT_EQ(list[0].name, "SocialCal");
	EXPECT_TRUE(db->GetIgnoreList(CAL).empty()) << "ignoring is one way";
	db->RemoveIgnore(ANN, CAL);
	EXPECT_TRUE(db->GetIgnoreList(ANN).empty());
}

TEST_F(SocialSqlite, LeaderboardSavesUpdatesAndRanks) {
	EXPECT_FALSE(db->GetPlayerScore(ANN, GAME_A).has_value());
	db->SaveScore(ANN, GAME_A, { 10.0f, 2.0f, 3.0f });
	db->SaveScore(BEN, GAME_A, { 20.0f, 1.0f, 1.0f });
	db->SaveScore(CAL, GAME_A, { 20.0f, 5.0f, 1.0f });

	const auto score = db->GetPlayerScore(ANN, GAME_A);
	ASSERT_TRUE(score.has_value());
	EXPECT_EQ(*score, (ILeaderboard::Score{ 10.0f, 2.0f, 3.0f }));

	// Descending: the highest primary first, the secondary breaks ties
	const auto descending = db->GetDescendingLeaderboard(GAME_A);
	ASSERT_EQ(descending.size(), 3u);
	EXPECT_EQ(descending[0].charId, CAL);
	EXPECT_EQ(descending[1].charId, BEN);
	EXPECT_EQ(descending[2].charId, ANN);
	EXPECT_EQ(descending[0].name, "SocialCal");
	EXPECT_EQ(descending[0].numTimesPlayed, 1u) << "a new score is the first play";

	// Ascending: the lowest first (races)
	const auto ascending = db->GetAscendingLeaderboard(GAME_A);
	ASSERT_EQ(ascending.size(), 3u);
	EXPECT_EQ(ascending[0].charId, ANN);
	EXPECT_EQ(ascending[2].charId, CAL);

	// Nimbus Station orders the secondary the other way around among equal primaries
	const auto ns = db->GetNsLeaderboard(GAME_A);
	ASSERT_EQ(ns.size(), 3u);
	EXPECT_EQ(ns[0].charId, BEN);
	EXPECT_EQ(ns[1].charId, CAL);

	// Avant Gardens Survival: the primary first, unless classic scoring puts the secondary first
	const auto ags = db->GetAgsLeaderboard(GAME_A);
	ASSERT_EQ(ags.size(), 3u);
	EXPECT_EQ(ags[0].charId, CAL);
}

TEST_F(SocialSqlite, UpdatingAScoreCountsAPlay) {
	db->SaveScore(ANN, GAME_B, { 5.0f, 0.0f, 0.0f });
	db->UpdateScore(ANN, GAME_B, { 7.0f, 0.0f, 0.0f }, true);
	db->IncrementTimesPlayed(ANN, GAME_B);
	db->IncrementNumWins(ANN, GAME_B);
	db->IncrementNumWins(ANN, GAME_B);
	EXPECT_EQ(db->GetPlayerScore(ANN, GAME_B)->primaryScore, 7.0f);
	const auto entries = db->GetDescendingLeaderboard(GAME_B);
	ASSERT_EQ(entries.size(), 1u);
	EXPECT_EQ(entries[0].numTimesPlayed, 3u); // the first play, the update and the increment
	EXPECT_EQ(entries[0].numWins, 2u);
	EXPECT_EQ(db->GetLeaderboardSizes().at(GAME_B), 1u);
	// Incrementing a score nobody has changes nothing
	db->IncrementNumWins(BEN, GAME_B);
	EXPECT_EQ(db->GetDescendingLeaderboard(GAME_B).size(), 1u);
}

// UpdateScore without countPlay (a second save of the same play) changes the score but not timesPlayed
TEST_F(SocialSqlite, UpdatingAScoreWithoutAPlay) {
	db->SaveScore(ANN, GAME_B, { 5.0f, 0.0f, 0.0f });
	db->UpdateScore(ANN, GAME_B, { 9.0f, 0.0f, 0.0f }, false);
	EXPECT_EQ(db->GetPlayerScore(ANN, GAME_B)->primaryScore, 9.0f);
	const auto entries = db->GetDescendingLeaderboard(GAME_B);
	ASSERT_EQ(entries.size(), 1u);
	EXPECT_EQ(entries[0].numTimesPlayed, 1u);
}

TEST_F(SocialSqlite, DonationTotalSumsThePrimaryScores) {
	constexpr uint32_t DONATION = 910003;
	db->SaveScore(ANN, DONATION, { 100.0f, 0.0f, 0.0f });
	db->SaveScore(BEN, DONATION, { 250.0f, 0.0f, 0.0f });
	EXPECT_EQ(db->GetDonationTotal(DONATION), 350u);
	db->DeleteLeaderboardScore(BEN, DONATION);
	EXPECT_EQ(db->GetDonationTotal(DONATION), 100u);
	db->ResetLeaderboard(DONATION);
	EXPECT_FALSE(db->GetPlayerScore(ANN, DONATION).has_value());
}

TEST_F(SocialSqlite, PersistentIdRangesDoNotOverlap) {
	const auto first = db->GetPersistentIdRange();
	EXPECT_EQ(first.maxID - first.minID, 199u);
	EXPECT_EQ(db->GetCurrentPersistentId(), first.maxID);
	const auto second = db->GetPersistentIdRange();
	EXPECT_EQ(second.minID, first.maxID + 1);
	EXPECT_EQ(db->GetCurrentPersistentId(), second.maxID);
}

TEST_F(SocialSqlite, RenamingClearsThePendingName) {
	db->SetPendingCharacterName(CAL, "SocialCalNew");
	EXPECT_EQ(db->GetCharacterInfo(CAL)->name, "SocialCal");
	EXPECT_EQ(db->GetCharacterInfo(CAL)->pendingName, "SocialCalNew");
	db->SetCharacterName(CAL, "SocialCalNew");
	EXPECT_EQ(db->GetCharacterInfo(CAL)->name, "SocialCalNew");
	EXPECT_TRUE(db->GetCharacterInfo(CAL)->pendingName.empty());
	EXPECT_FALSE(db->GetCharacterInfo(CAL)->needsRename);
	EXPECT_TRUE(db->IsNameInUse("SocialCalNew"));
	EXPECT_FALSE(db->IsNameInUse("SocialCal"));
	db->SetCharacterName(CAL, "SocialCal");
}

// A rejected name: the pending name is cleared and the character must be renamed; the player's next name clears that
TEST_F(SocialSqlite, ARejectedNameAsksForANewOne) {
	db->SetPendingCharacterName(CAL, "SocialCalBad");
	db->RejectPendingCharacterName(CAL);
	const auto rejected = db->GetCharacterInfo(CAL);
	ASSERT_TRUE(rejected);
	EXPECT_EQ(rejected->name, "SocialCal");
	EXPECT_TRUE(rejected->pendingName.empty());
	EXPECT_TRUE(rejected->needsRename);
	db->SetPendingCharacterName(CAL, "SocialCalGood");
	EXPECT_FALSE(db->GetCharacterInfo(CAL)->needsRename);
	EXPECT_EQ(db->GetCharacterInfo(CAL)->pendingName, "SocialCalGood");
	db->SetPendingCharacterName(CAL, "");
}

TEST_F(SocialSqlite, MasterInfoIsReplacedNotAdded) {
	db->SetMasterInfo({ "10.0.0.1", 1000, "first" });
	db->SetMasterInfo({ "10.0.0.2", 2000, "second" });
	const auto info = db->GetMasterInfo();
	ASSERT_TRUE(info.has_value());
	EXPECT_EQ(info->ip, "10.0.0.2");
	EXPECT_EQ(info->port, 2000u);
	EXPECT_EQ(info->password, "second");
}

TEST_F(SocialSqlite, RewardCodesAreKeptOncePerAccount) {
	db->InsertRewardCode(accountId, 77);
	db->InsertRewardCode(accountId, 77);
	db->InsertRewardCode(accountId, 78);
	auto codes = db->GetRewardCodesByAccountID(accountId);
	std::ranges::sort(codes);
	EXPECT_EQ(codes, (std::vector<uint32_t>{ 77, 78 }));
	EXPECT_TRUE(db->GetRewardCodesByAccountID(accountId + 1000).empty());
}
