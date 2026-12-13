#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "CppSQLite3.h"

namespace {
	// Row 1 returns abs(-2^62). Row 2 computes abs(-2^63), which SQLite rejects
	// with an "integer overflow" error, so the first step succeeds and the second
	// one fails. The argument depends on x so SQLite cannot evaluate it up front.
	// No ORDER BY, because sorting would evaluate every row on the first step.
	constexpr const char* g_failOnSecondRowQuery = "SELECT abs(x * -4611686018427387904) FROM t;";
	constexpr int64_t g_firstRowValue = 4611686018427387904;

	void ExpectIntegerOverflowError(const CppSQLite3Exception& e) {
		EXPECT_EQ(e.errorCode(), SQLITE_ERROR);
		ASSERT_NE(e.errorMessage(), nullptr);
		EXPECT_NE(std::string(e.errorMessage()).find("integer overflow"), std::string::npos) << e.errorMessage();
	}
}

class CppSQLite3Tests : public ::testing::Test {
protected:
	void SetUp() override {
		m_Db.open(":memory:");
		m_Db.execDML("CREATE TABLE t (x INTEGER); INSERT INTO t VALUES (1), (2);");
	}

	CppSQLite3DB m_Db{};
};

// A query from a statement borrows the statement's VM. An error in nextRow used
// to finalize that VM, and the statement then finalized it again (use after free).
TEST_F(CppSQLite3Tests, StatementQueryErrorLeavesStatementUsable) {
	auto stmt = m_Db.compileStatement(g_failOnSecondRowQuery);

	{
		auto query = stmt.execQuery();
		ASSERT_FALSE(query.eof());
		EXPECT_EQ(query.getInt64Field(0), g_firstRowValue);

		try {
			query.nextRow();
			FAIL() << "nextRow should have thrown";
		} catch (const CppSQLite3Exception& e) {
			ExpectIntegerOverflowError(e);
		}
	}

	// The statement still owns a live VM, so it can run again.
	auto query = stmt.execQuery();
	ASSERT_FALSE(query.eof());
	EXPECT_EQ(query.getInt64Field(0), g_firstRowValue);
	EXPECT_THROW(query.nextRow(), CppSQLite3Exception);
}

// Assigning into a default constructed query used to leave mpDB uninitialized,
// so the error path read the error message from a garbage handle.
TEST_F(CppSQLite3Tests, AssignedQueryReportsStepError) {
	auto stmt = m_Db.compileStatement(g_failOnSecondRowQuery);

	CppSQLite3Query query;
	query = stmt.execQuery();
	ASSERT_FALSE(query.eof());

	try {
		query.nextRow();
		FAIL() << "nextRow should have thrown";
	} catch (const CppSQLite3Exception& e) {
		ExpectIntegerOverflowError(e);
	}
}

// The copy constructor used to leave mpDB uninitialized in the new query.
TEST_F(CppSQLite3Tests, CopiedQueryReportsStepError) {
	auto stmt = m_Db.compileStatement(g_failOnSecondRowQuery);

	auto original = stmt.execQuery();
	CppSQLite3Query query(original);
	ASSERT_FALSE(query.eof());

	try {
		query.nextRow();
		FAIL() << "nextRow should have thrown";
	} catch (const CppSQLite3Exception& e) {
		ExpectIntegerOverflowError(e);
	}
}

// A query from CppSQLite3DB::execQuery owns its VM and must still finalize it
// on error, or the database cannot be closed.
TEST_F(CppSQLite3Tests, OwnedQueryErrorFinalizesVM) {
	{
		auto query = m_Db.execQuery(g_failOnSecondRowQuery);
		ASSERT_FALSE(query.eof());
		EXPECT_EQ(query.getInt64Field(0), g_firstRowValue);

		try {
			query.nextRow();
			FAIL() << "nextRow should have thrown";
		} catch (const CppSQLite3Exception& e) {
			ExpectIntegerOverflowError(e);
		}
	}

	// close() throws if any statement on the connection was never finalized.
	EXPECT_NO_THROW(m_Db.close());
}
