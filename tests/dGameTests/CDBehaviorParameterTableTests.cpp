// BehaviorParameter kept as sorted rows (issue 622): the same answers as the map it replaced
#include <gtest/gtest.h>

#include "GameDependencies.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDBehaviorParameterTable.h"

class CDBehaviorParameterTableTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE BehaviorParameter (behaviorID INTEGER, parameterID TEXT, value REAL);");
		// Out of order, a repeated row (the first is kept) and a behavior ID above 2^31
		CDClientDatabase::ExecuteDML(
			"INSERT INTO BehaviorParameter VALUES (20, 'max range', 8), (10, 'action', 1234), (20, 'action', 99), "
			"(10, 'duration', 2.5), (20, 'max range', 30), (3000000000, 'action', 7), (5, 'zzz', -1);");
		CDClientManager::GetTable<CDBehaviorParameterTable>()->LoadValuesFromDatabase();
	}
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(CDBehaviorParameterTableTest, ValuesByBehaviorAndName) {
	auto* const table = CDClientManager::GetTable<CDBehaviorParameterTable>();
	EXPECT_FLOAT_EQ(table->GetValue(10, "action"), 1234.0f);
	EXPECT_FLOAT_EQ(table->GetValue(10, "duration"), 2.5f);
	EXPECT_FLOAT_EQ(table->GetValue(20, "action"), 99.0f);
	EXPECT_FLOAT_EQ(table->GetValue(20, "max range"), 8.0f);
	EXPECT_FLOAT_EQ(table->GetValue(3000000000u, "action"), 7.0f);
	EXPECT_FLOAT_EQ(table->GetValue(5, "zzz"), -1.0f);
	// Missing behavior, missing parameter, unknown name: the default
	EXPECT_FLOAT_EQ(table->GetValue(11, "action", 3.0f), 3.0f);
	EXPECT_FLOAT_EQ(table->GetValue(20, "duration", 4.0f), 4.0f);
	EXPECT_FLOAT_EQ(table->GetValue(10, "no such parameter", 5.0f), 5.0f);
}

TEST_F(CDBehaviorParameterTableTest, AllParametersOfABehavior) {
	auto* const table = CDClientManager::GetTable<CDBehaviorParameterTable>();
	EXPECT_EQ(table->GetParametersByBehaviorID(10), (std::map<std::string, float>{ { "action", 1234.0f }, { "duration", 2.5f } }));
	EXPECT_EQ(table->GetParametersByBehaviorID(20), (std::map<std::string, float>{ { "action", 99.0f }, { "max range", 8.0f } }));
	EXPECT_TRUE(table->GetParametersByBehaviorID(11).empty());
}

TEST_F(CDBehaviorParameterTableTest, ReloadKeepsTheAnswers) {
	auto* const table = CDClientManager::GetTable<CDBehaviorParameterTable>();
	CDClientManager::ResetTables();
	table->LoadValuesFromDatabase();
	EXPECT_FLOAT_EQ(table->GetValue(10, "action"), 1234.0f);
	EXPECT_EQ(table->GetParametersByBehaviorID(20).size(), 2u);
}
