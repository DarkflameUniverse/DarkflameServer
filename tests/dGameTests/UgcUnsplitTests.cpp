#include "CppSQLite3.h"
#include "dCommonVars.h"
#include "GeneralUtils.h"
#include "IUgc.h"

#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

// The unsplit save cleanup the MySQL and SQLite backends run, against the SQLite migration that adds ugc_unsplit
class UgcUnsplitTests : public ::testing::Test {
protected:
	void SetUp() override {
		m_Db.open(":memory:");
		m_Db.execDML("CREATE TABLE ugc (id BIGINT NOT NULL PRIMARY KEY);");

		const auto migration = std::filesystem::path(__FILE__).parent_path() / "../../migrations/dlu/sqlite/10_ugc_unsplit.sql";
		std::ifstream file(migration);
		ASSERT_TRUE(file.is_open()) << migration;
		// As the migration runner reads it: the lines joined without their ends, then split at every semicolon
		std::string sql;
		std::string line;
		while (std::getline(file, line)) sql += line;
		for (const auto& statement : GeneralUtils::SplitString(sql, ';')) {
			if (statement.find_first_not_of(" \t\r\n") == std::string::npos) continue;
			m_Db.execDML(statement.c_str());
		}
	}

	void Unsplit(const LWOOBJID id) {
		m_Db.execDML(("INSERT INTO ugc_unsplit (id, account_id, character_id, lxfml) VALUES (" + std::to_string(id) + ", 1, 1, x'00');").c_str());
	}

	void Model(const LWOOBJID id, const std::optional<LWOOBJID> unsplitId) {
		m_Db.execDML(("INSERT INTO ugc (id, unsplit_id) VALUES (" + std::to_string(id) + ", " + (unsplitId ? std::to_string(*unsplitId) : "NULL") + ");").c_str());
	}

	// What DeleteUgcModelData does
	void DeleteModel(const LWOOBJID id) {
		auto statement = m_Db.compileStatement(IUgc::DELETE_MODEL_UNSPLIT_SQL);
		statement.bind(1, static_cast<sqlite_int64>(id));
		statement.bind(2, static_cast<sqlite_int64>(id));
		statement.execDML();
		m_Db.execDML(("DELETE FROM ugc WHERE id = " + std::to_string(id) + ";").c_str());
	}

	bool HasUnsplit(const LWOOBJID id) {
		return m_Db.execScalar(("SELECT COUNT(*) FROM ugc_unsplit WHERE id = " + std::to_string(id) + ";").c_str()) == 1;
	}

	CppSQLite3DB m_Db{};
};

TEST_F(UgcUnsplitTests, TheMigrationIndexesUnsplitId) {
	EXPECT_EQ(m_Db.execScalar("SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND name = 'ugc_unsplit_id' AND tbl_name = 'ugc';"), 1);
}

TEST_F(UgcUnsplitTests, ASaveIsKeptWhileAnyModelSplitFromItIs) {
	Unsplit(100);
	Model(1, 100);
	Model(2, 100);

	DeleteModel(1);
	EXPECT_TRUE(HasUnsplit(100));

	DeleteModel(2);
	EXPECT_FALSE(HasUnsplit(100));
}

TEST_F(UgcUnsplitTests, DeletingAModelLeavesOtherSavesAlone) {
	Unsplit(100);
	Unsplit(200);
	Model(1, 100);
	Model(3, std::nullopt);

	// A model with no save, and a save no model points to (only the sweep removes that one)
	DeleteModel(3);
	EXPECT_TRUE(HasUnsplit(100));
	EXPECT_TRUE(HasUnsplit(200));

	DeleteModel(1);
	EXPECT_FALSE(HasUnsplit(100));
	EXPECT_TRUE(HasUnsplit(200));
}

TEST_F(UgcUnsplitTests, TheSweepRemovesSavesNoModelPointsTo) {
	Unsplit(100);
	Unsplit(200);
	Model(1, 100);
	Model(2, std::nullopt);

	m_Db.execDML(IUgc::REMOVE_UNREFERENCED_UNSPLIT_SQL);
	EXPECT_TRUE(HasUnsplit(100));
	EXPECT_FALSE(HasUnsplit(200));
}
