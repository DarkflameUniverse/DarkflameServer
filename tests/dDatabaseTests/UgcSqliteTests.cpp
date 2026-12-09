/**
 * The UGC database functions on SQLite alone: stored models and their reprocessing, unsplit saves, the dashboard's
 * lookup (list, search, placements, mail) and the modular build rows, against the database the environment in
 * ChatHistorySqliteTests.cpp creates and migrates.
 */
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <sstream>

#include "eGameMasterLevel.h"
#include "SQLiteDatabase.h"

namespace {
	constexpr LWOOBJID ANNA = 1152921510000500001;
	constexpr LWOOBJID BERT = 1152921510000500002;
	constexpr LWOOBJID PROPERTY_ANNA = 1152921510000500011;
	constexpr LWOOBJID PROPERTY_BERT = 1152921510000500012;
	constexpr LWOOBJID UGC_A1 = 1152921510000500101;
	constexpr LWOOBJID UGC_A2 = 1152921510000500102;
	constexpr LWOOBJID UGC_B1 = 1152921510000500103;
	constexpr LWOOBJID PLACED_A1 = 1152921510000500201;
	constexpr LWOOBJID PLACED_A2 = 1152921510000500202;
	constexpr LWOOBJID PLACED_B1 = 1152921510000500203;
	constexpr LWOOBJID BUILD_A = 1152921510000500301;
	constexpr LWOOBJID BUILD_B = 1152921510000500302;
	constexpr LWOOBJID UNSPLIT_KEPT = 1152921510000500401;
	constexpr uint32_t MAP = 1150;
	constexpr LOT MODEL_ITEM_LOT = 6000;

	std::stringstream Lxfml(const std::string& text) {
		std::stringstream stream;
		stream << text;
		return stream;
	}

	// Writes a row of ugc_unsplit directly: refused while a row with the id exists
	void RawUnsplit(const LWOOBJID id, SQLiteDatabase& db, const uint32_t account) {
		db.ExecuteCustomQuery("INSERT INTO ugc_unsplit (id, account_id, character_id, lxfml) VALUES (" + std::to_string(id) + ", " + std::to_string(account) + ", " + std::to_string(ANNA) + ", x'00');");
	}

	class UgcSqlite : public ::testing::Test {
	protected:
		static inline std::unique_ptr<SQLiteDatabase> db;
		static inline uint32_t annaAccount = 0;
		static inline uint32_t bertAccount = 0;

		static void Place(const LWOOBJID property, const LWOOBJID placedId, const LWOOBJID ugcId, const std::string& name) {
			IPropertyContents::Model model;
			model.id = placedId;
			model.lot = 14;
			model.ugcId = ugcId;
			db->InsertNewPropertyModel(property, model, name);
		}

		static void SetUpTestSuite() {
			db = std::make_unique<SQLiteDatabase>();
			db->Connect();
			db->InsertNewAccount("ugcAnna", "$2a$12$hash", eGameMasterLevel::CIVILIAN);
			db->InsertNewAccount("ugcBert", "$2a$12$hash", eGameMasterLevel::CIVILIAN);
			annaAccount = db->GetAccountInfo("ugcAnna")->id;
			bertAccount = db->GetAccountInfo("ugcBert")->id;
			db->InsertNewCharacter(ICharInfo::Info{ "UgcAnna", "", ANNA, annaAccount, false, 0, static_cast<ePermissionMap>(0) });
			db->InsertNewCharacter(ICharInfo::Info{ "UgcBert", "", BERT, bertAccount, false, 0, static_cast<ePermissionMap>(0) });

			const auto property = [](const LWOOBJID id, const LWOOBJID owner, const std::string& name) {
				IProperty::Info info{};
				info.id = id;
				info.ownerId = owner;
				info.cloneId = db->GetCharacterInfo(owner)->cloneId;
				info.name = name;
				db->InsertNewProperty(info, 1, LWOZONEID(MAP, 0, info.cloneId));
			};
			property(PROPERTY_ANNA, ANNA, "Anna's Place");
			property(PROPERTY_BERT, BERT, "Bert's Barn");

			auto a1 = Lxfml("<A1/>");
			auto a2 = Lxfml("<A2/>");
			auto b1 = Lxfml("<B1/>");
			db->InsertNewUgcModel(a1, UGC_A1, annaAccount, ANNA, 0, std::nullopt);
			db->InsertNewUgcModel(a2, UGC_A2, annaAccount, ANNA, 0, std::nullopt);
			db->InsertNewUgcModel(b1, UGC_B1, bertAccount, BERT, 0, std::nullopt);
			Place(PROPERTY_ANNA, PLACED_A1, UGC_A1, "Red Tower");
			Place(PROPERTY_ANNA, PLACED_A2, UGC_A2, "");
			Place(PROPERTY_BERT, PLACED_B1, UGC_B1, "Barn Door");

			db->SetUgcModelStats(UGC_A1, 50, 1000, 2000);
			db->SetUgcModelStats(UGC_A2, 10, 500, 0);
			db->SetUgcModelProcessed(UGC_A2, IUgc::eProcessState::DONE, 1, "", false);
			db->SetUgcModelProcessStats(UGC_A2, { 1200, 900, 4000 });

			db->InsertUgcBuild("1:100+2:200", BUILD_A, ANNA);
			db->InsertUgcBuild("3:300", BUILD_B, BERT);
			db->SetModularBuildProcessed(BUILD_A, IUgc::eProcessState::DONE, 1, "");
			db->SetModularBuildProcessStats(BUILD_A, { 800, 600, 2048 });

			const auto mail = [](const LWOOBJID receiver, const std::string& name, const LOT lot, const LWOOBJID subkey) {
				MailInfo info;
				info.senderUsername = "Sender";
				info.recipient = name;
				info.receiverId = receiver;
				info.subject = "Gift";
				info.body = "Body";
				info.itemID = 1152921510000500501;
				info.itemCount = 1;
				info.itemLOT = lot;
				info.itemSubkey = subkey;
				db->InsertNewMail(info);
			};
			mail(ANNA, "UgcAnna", MODEL_ITEM_LOT, 0);
			mail(BERT, "UgcBert", 7000, BUILD_A);
			mail(BERT, "UgcBert", 7001, 99);
		}

		static void TearDownTestSuite() {
			if (db) db->Destroy("UgcSqliteTests");
			db.reset();
		}
	};

	std::vector<LWOOBJID> Ids(const std::vector<IUgcLookup::UgcEntry>& entries) {
		std::vector<LWOOBJID> ids;
		for (const auto& entry : entries) ids.push_back(entry.id);
		return ids;
	}

	bool Has(const std::vector<LWOOBJID>& ids, const LWOOBJID id) { return std::ranges::find(ids, id) != ids.end(); }

	IUgcLookup::UgcListQuery Query(const std::string& owner) {
		IUgcLookup::UgcListQuery query;
		query.search.field = IUgcLookup::UgcSearch::eField::OWNER;
		query.search.text = owner;
		return query;
	}
}

TEST_F(UgcSqlite, ModelsOfAPropertyAndAllModels) {
	const auto onAnna = db->GetUgcModels(PROPERTY_ANNA);
	ASSERT_EQ(onAnna.size(), 2u);
	std::vector<LWOOBJID> ids;
	for (const auto& model : onAnna) {
		ids.push_back(model.id);
		if (model.id == UGC_A1) {
			EXPECT_EQ(model.modelID, PLACED_A1);
			EXPECT_EQ(model.lxfmlData.str(), "<A1/>");
		}
	}
	EXPECT_TRUE(Has(ids, UGC_A1));
	EXPECT_TRUE(Has(ids, UGC_A2));
	EXPECT_TRUE(db->GetUgcModels(1152921510000599999).empty());

	std::vector<LWOOBJID> all;
	for (const auto& model : db->GetAllUgcModels()) all.push_back(model.id);
	EXPECT_TRUE(Has(all, UGC_A1));
	EXPECT_TRUE(Has(all, UGC_B1));
}

TEST_F(UgcSqlite, UpdatingAModelRequeuesIt) {
	constexpr LWOOBJID id = 1152921510000500111;
	auto first = Lxfml("<first/>");
	db->InsertNewUgcModel(first, id, annaAccount, ANNA, 0, std::nullopt);
	Place(PROPERTY_ANNA, 1152921510000500211, id, "Updated");
	db->SetUgcModelProcessed(id, IUgc::eProcessState::FAILED, 3, "no bricks", true);
	auto info = db->GetUgcProcessInfo(id);
	ASSERT_TRUE(info);
	EXPECT_EQ(info->state, IUgc::eProcessState::FAILED);
	EXPECT_EQ(info->attempts, 3u);
	EXPECT_EQ(info->error, "no bricks");

	auto second = Lxfml("<second/>");
	db->UpdateUgcModelData(id, second, 4000000000);
	const auto model = db->GetUgcModel(id);
	ASSERT_TRUE(model);
	EXPECT_EQ(model->lxfmlData.str(), "<second/>");
	info = db->GetUgcProcessInfo(id);
	ASSERT_TRUE(info);
	EXPECT_EQ(info->state, IUgc::eProcessState::PENDING);
	EXPECT_EQ(info->attempts, 0u);
	EXPECT_TRUE(info->error.empty());
	EXPECT_EQ(info->processAfter, 4000000000);
}

TEST_F(UgcSqlite, UnreferencedModelsAndUnsplitSavesAreRemoved) {
	constexpr LWOOBJID orphan = 1152921510000500121;
	constexpr LWOOBJID orphanUnsplit = 1152921510000500421;
	constexpr LWOOBJID kept = 1152921510000500122;
	auto data = Lxfml("<orphan/>");
	auto keptData = Lxfml("<kept/>");
	auto unsplitData = Lxfml("<unsplit/>");
	auto keptUnsplit = Lxfml("<unsplit/>");
	db->InsertUnsplitUgcModel(unsplitData, orphanUnsplit, annaAccount, ANNA);
	db->InsertUnsplitUgcModel(keptUnsplit, UNSPLIT_KEPT, annaAccount, ANNA);
	db->InsertNewUgcModel(data, orphan, annaAccount, ANNA, 0, orphanUnsplit);
	db->InsertNewUgcModel(keptData, kept, annaAccount, ANNA, 0, UNSPLIT_KEPT);
	Place(PROPERTY_ANNA, 1152921510000500222, kept, "Kept");

	// The unsplit save is stored: the same id is refused
	EXPECT_ANY_THROW(RawUnsplit(orphanUnsplit, *db, annaAccount));

	db->RemoveUnreferencedUgcModels();
	EXPECT_FALSE(db->GetUgcModel(orphan)) << "a model on no property is removed";
	EXPECT_TRUE(db->GetUgcModel(kept));
	EXPECT_TRUE(db->GetUgcModel(UGC_A1));
	// Its unsplit save goes with it; the one a placed model came from stays
	EXPECT_NO_THROW(RawUnsplit(orphanUnsplit, *db, annaAccount));
	EXPECT_ANY_THROW(RawUnsplit(UNSPLIT_KEPT, *db, annaAccount));
}

TEST_F(UgcSqlite, LastSaveOfAPropertyIsStored) {
	auto info = db->GetPropertyInfo(PROPERTY_BERT);
	ASSERT_TRUE(info);
	info->lastUpdatedTime = 1700000123;
	db->UpdateLastSave(*info);
	EXPECT_EQ(db->GetPropertyInfo(PROPERTY_BERT)->lastUpdatedTime, 1700000123u);
	EXPECT_EQ(db->GetPropertyInfo(PROPERTY_ANNA)->name, "Anna's Place") << "other properties are not touched";
}

TEST_F(UgcSqlite, ModularBuildsAreDeletedAndTimed) {
	constexpr LWOOBJID id = 1152921510000500331;
	db->InsertUgcBuild("9:900", id, BERT);
	ASSERT_TRUE(db->GetModularBuildProcessInfo(id));
	db->SetModularBuildProcessStats(id, { 111, 222, 333 });
	auto [entries, total] = db->ListUgc(IUgcLookup::eUgcKind::MODULAR, [] {
		IUgcLookup::UgcListQuery query;
		query.search.field = IUgcLookup::UgcSearch::eField::LOT;
		query.search.number = 900;
		return query;
	}());
	ASSERT_EQ(total, 1u);
	ASSERT_EQ(entries.size(), 1u);
	EXPECT_EQ(entries[0].processMs, 111u);
	EXPECT_EQ(entries[0].processCpuMs, 222u);
	EXPECT_EQ(entries[0].processMemoryKb, 333u);

	db->DeleteUgcBuild(id);
	EXPECT_FALSE(db->GetModularBuildProcessInfo(id));
	const auto pending = db->GetModularBuildsToProcess(1000);
	EXPECT_TRUE(std::ranges::none_of(pending, [id](const auto& build) { return build.id == id; }));
	db->DeleteUgcBuild(id); // gone already: nothing happens
}

TEST_F(UgcSqlite, ListOfModelsByOwner) {
	// Only A1 and A2 are Anna's at the start of the suite; tests that add models add them to Anna as well, so count by id
	auto query = Query("UgcAnna");
	query.limit = 100;
	auto [entries, total] = db->ListUgc(IUgcLookup::eUgcKind::MODEL, query);
	const auto ids = Ids(entries);
	EXPECT_EQ(total, entries.size());
	EXPECT_TRUE(Has(ids, UGC_A1));
	EXPECT_TRUE(Has(ids, UGC_A2));
	EXPECT_FALSE(Has(ids, UGC_B1));

	// Newest first by default: the higher id before the lower
	EXPECT_LT(std::ranges::find(ids, UGC_A2) - ids.begin(), std::ranges::find(ids, UGC_A1) - ids.begin());
	query.sort = IUgcLookup::eSort::OLDEST;
	const auto oldest = Ids(db->ListUgc(IUgcLookup::eUgcKind::MODEL, query).first);
	EXPECT_LT(std::ranges::find(oldest, UGC_A1) - oldest.begin(), std::ranges::find(oldest, UGC_A2) - oldest.begin());

	query.sort = IUgcLookup::eSort::BRICKS;
	const auto byBricks = Ids(db->ListUgc(IUgcLookup::eUgcKind::MODEL, query).first);
	EXPECT_EQ(byBricks.front(), UGC_A1) << "most bricks first";
	query.reverse = true;
	const auto fewest = Ids(db->ListUgc(IUgcLookup::eUgcKind::MODEL, query).first);
	EXPECT_NE(fewest.front(), UGC_A1) << "the other direction";
	query.reverse = false;

	query.sort = IUgcLookup::eSort::SLOWEST;
	EXPECT_EQ(Ids(db->ListUgc(IUgcLookup::eUgcKind::MODEL, query).first).front(), UGC_A2) << "A2 is the only timed one";

	// A state filter
	query.sort = IUgcLookup::eSort::NEWEST;
	query.state = IUgc::eProcessState::DONE;
	const auto done = db->ListUgc(IUgcLookup::eUgcKind::MODEL, query);
	ASSERT_GE(done.second, 1u);
	EXPECT_EQ(Ids(done.first), std::vector<LWOOBJID>{ UGC_A2 });
	query.state.reset();

	// A page: one entry, the total is of all that match
	query.limit = 1;
	query.offset = 1;
	const auto page = db->ListUgc(IUgcLookup::eUgcKind::MODEL, query);
	EXPECT_EQ(page.first.size(), 1u);
	EXPECT_EQ(page.second, total);
	query.offset = 1000;
	EXPECT_TRUE(db->ListUgc(IUgcLookup::eUgcKind::MODEL, query).first.empty());
}

TEST_F(UgcSqlite, ListEntriesCarryTheirFields) {
	IUgcLookup::UgcListQuery query;
	query.search.field = IUgcLookup::UgcSearch::eField::ID;
	query.search.number = static_cast<int64_t>(UGC_A1);
	const auto [entries, total] = db->ListUgc(IUgcLookup::eUgcKind::MODEL, query);
	ASSERT_EQ(total, 1u);
	ASSERT_EQ(entries.size(), 1u);
	const auto& entry = entries[0];
	EXPECT_EQ(entry.kind, IUgcLookup::eUgcKind::MODEL);
	EXPECT_EQ(entry.id, UGC_A1);
	EXPECT_EQ(entry.characterId, ANNA);
	EXPECT_EQ(entry.characterName, "UgcAnna");
	EXPECT_EQ(entry.accountId, annaAccount);
	EXPECT_EQ(entry.accountName, "ugcAnna");
	EXPECT_EQ(entry.state, IUgc::eProcessState::PENDING);
	EXPECT_EQ(entry.detail, "weedeater.lxfml");
	EXPECT_EQ(entry.bricks, 50u);
	EXPECT_EQ(entry.triangles, 1000u);
	EXPECT_EQ(entry.trianglesBefore, 2000u);
	EXPECT_EQ(entry.modelName, "Red Tower");

	const auto build = db->GetUgcEntries({ BUILD_A });
	ASSERT_EQ(build.size(), 1u);
	EXPECT_EQ(build[0].kind, IUgcLookup::eUgcKind::MODULAR);
	EXPECT_EQ(build[0].detail, "1:100+2:200");
	EXPECT_EQ(build[0].state, IUgc::eProcessState::DONE);
	EXPECT_EQ(build[0].processMs, 800u);
	EXPECT_EQ(build[0].processMemoryKb, 2048u);
}

TEST_F(UgcSqlite, SearchFindsBothKindsByEveryField) {
	using eField = IUgcLookup::UgcSearch::eField;
	const auto search = [](const eField field, const std::string& text, const std::optional<int64_t> number = std::nullopt) {
		IUgcLookup::UgcSearch s;
		s.field = field;
		s.text = text;
		s.number = number;
		return Ids(db->SearchUgc(s, 50));
	};

	const auto owner = search(eField::OWNER, "UgcBert");
	EXPECT_TRUE(Has(owner, UGC_B1));
	EXPECT_TRUE(Has(owner, BUILD_B));
	EXPECT_FALSE(Has(owner, UGC_A1));
	EXPECT_TRUE(Has(search(eField::OWNER, "ugcAnna"), UGC_A1)) << "the account name matches too";

	EXPECT_EQ(search(eField::MODEL, "Red Tower"), std::vector<LWOOBJID>{ UGC_A1 });
	EXPECT_TRUE(Has(search(eField::MODEL, "weedeater"), UGC_B1)) << "the upload's file name";
	const auto property = search(eField::PROPERTY, "Bert's Barn");
	EXPECT_EQ(property, std::vector<LWOOBJID>{ UGC_B1 });

	EXPECT_EQ(search(eField::ID, "", static_cast<int64_t>(UGC_A1)), std::vector<LWOOBJID>{ UGC_A1 });
	const auto byProperty = search(eField::ID, "", static_cast<int64_t>(PROPERTY_BERT));
	EXPECT_EQ(byProperty, std::vector<LWOOBJID>{ UGC_B1 }) << "an id search also matches the property it is placed on";
	const auto byPlaced = search(eField::ID, "", static_cast<int64_t>(PLACED_A2));
	EXPECT_EQ(byPlaced, std::vector<LWOOBJID>{ UGC_A2 });

	const auto byLot = search(eField::LOT, "", 14);
	EXPECT_TRUE(Has(byLot, UGC_A1));
	EXPECT_TRUE(Has(byLot, UGC_B1));
	EXPECT_FALSE(Has(byLot, BUILD_A));
	EXPECT_EQ(search(eField::LOT, "", 100), std::vector<LWOOBJID>{ BUILD_A }) << "a module of a car or rocket";
	EXPECT_EQ(search(eField::LOT, "", 200), std::vector<LWOOBJID>{ BUILD_A }) << "the last module";

	EXPECT_TRUE(search(eField::ANY, "NobodyHasThisName").empty());
	// The limit applies to each kind
	IUgcLookup::UgcSearch any;
	EXPECT_LE(db->SearchUgc(any, 1).size(), 2u);
}

TEST_F(UgcSqlite, PlacementsNameTheModelPropertyAndOwner) {
	const auto placements = db->GetUgcPlacements({ UGC_A1, UGC_B1 });
	ASSERT_EQ(placements.size(), 2u);
	EXPECT_EQ(placements[0].ugcId, UGC_A1) << "ordered by the placed object's id";
	EXPECT_EQ(placements[0].modelId, PLACED_A1);
	EXPECT_EQ(placements[0].lot, 14);
	EXPECT_EQ(placements[0].propertyId, PROPERTY_ANNA);
	EXPECT_EQ(placements[0].propertyName, "Anna's Place");
	EXPECT_EQ(placements[0].ownerId, ANNA);
	EXPECT_EQ(placements[0].ownerName, "UgcAnna");
	EXPECT_EQ(placements[0].zoneId, MAP);
	EXPECT_EQ(placements[0].modelName, "Red Tower");
	EXPECT_EQ(placements[1].ownerName, "UgcBert");
	EXPECT_TRUE(db->GetUgcPlacements({}).empty());
	EXPECT_TRUE(db->GetUgcPlacements({ BUILD_A }).empty()) << "a modular build is not placed on a property";
}

TEST_F(UgcSqlite, MailWithACreationAttached) {
	const auto mail = db->GetUgcMail({ BUILD_A }, MODEL_ITEM_LOT);
	ASSERT_EQ(mail.size(), 2u);
	EXPECT_EQ(mail[0].subkey, BUILD_A) << "newest first";
	EXPECT_EQ(mail[0].receiverId, BERT);
	EXPECT_EQ(mail[0].receiverName, "UgcBert");
	EXPECT_EQ(mail[0].lot, 7000);
	EXPECT_EQ(mail[1].lot, MODEL_ITEM_LOT);
	EXPECT_EQ(mail[1].receiverId, ANNA);

	// Without subkeys only the model item matches
	const auto items = db->GetUgcMail({}, MODEL_ITEM_LOT);
	ASSERT_EQ(items.size(), 1u);
	EXPECT_EQ(items[0].lot, MODEL_ITEM_LOT);
	EXPECT_TRUE(db->GetUgcMail({ 12345 }, 5).empty());
}

// The creator is required by the interface (both callers pass the building player), so the row always carries it
TEST_F(UgcSqlite, ModularBuildRecordsItsCreator) {
	db->InsertUgcBuild("8:800", 1152921510000500341, ANNA);
	EXPECT_TRUE(db->GetModularBuildProcessInfo(1152921510000500341));
	const auto list = db->GetModularBuildProcessList(std::nullopt, "", 0, 10);
	bool found = false;
	for (const auto& info : list) {
		if (info.id != 1152921510000500341) continue;
		found = true;
		EXPECT_EQ(info.characterId, ANNA);
	}
	EXPECT_TRUE(found);
}
