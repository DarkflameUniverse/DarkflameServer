// The jetpack skill behavior: its parameters become the SetJetPackMode the server sends
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDBehaviorParameterTable.h"
#include "CDBehaviorTemplateTable.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "JetPackBehavior.h"

class JetPackBehaviorTests : public GameDependenciesTest {
protected:
	// The GM jetpack (no bypass_checks, no warning effect) and the jetpack pads' test jetpack
	static constexpr uint32_t GM_JETPACK = 990101;
	static constexpr uint32_t PAD_JETPACK = 990102;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE BehaviorTemplate (behaviorID INTEGER, templateID INTEGER, effectID INTEGER, effectHandle TEXT);");
		CDClientDatabase::ExecuteDML("INSERT INTO BehaviorTemplate VALUES (990101, 31, 167, ''), (990102, 31, 167, '');");
		CDClientDatabase::ExecuteDML("CREATE TABLE BehaviorParameter (behaviorID INTEGER, parameterID TEXT, value REAL);");
		CDClientDatabase::ExecuteDML(
			"INSERT INTO BehaviorParameter VALUES (990101, 'airspeed', 20), (990101, 'max_airspeed', 30), "
			"(990101, 'vertical_velocity', 1.5), (990101, 'enable_hover', 0), "
			"(990102, 'airspeed', 10), (990102, 'max_airspeed', 15), (990102, 'vertical_velocity', 0.4), "
			"(990102, 'enable_hover', 0), (990102, 'bypass_checks', 0), (990102, 'warning_effect_id', 7094);");
		CDClientManager::GetEntriesMutable<CDBehaviorTemplateTable>().clear();
		CDBehaviorTemplateTable::Instance().LoadValuesFromDatabase();
		CDBehaviorParameterTable::Instance().LoadValuesFromDatabase();
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDBehaviorTemplateTable>().clear();
		CDClientManager::GetEntriesMutable<CDBehaviorParameterTable>().clear();
		TearDownDependencies();
	}

	static std::unique_ptr<JetPackBehavior> Load(const uint32_t id) {
		auto behavior = std::make_unique<JetPackBehavior>(id);
		Behavior::Cache.erase(id);
		behavior->Load();
		return behavior;
	}
};

// Live's SetJetPackMode for the GM jetpack: the checks bypassed and the warning effect the jetpack's own effect
TEST_F(JetPackBehaviorTests, WithoutCheckParametersTheChecksAreBypassedAndTheWarningKeepsTheEffect) {
	const auto behavior = Load(GM_JETPACK);
	EXPECT_TRUE(behavior->m_BypassChecks);
	EXPECT_EQ(behavior->m_WarningEffectID, 167);
	EXPECT_FLOAT_EQ(behavior->m_Airspeed, 20.0f);
	EXPECT_FLOAT_EQ(behavior->m_MaxAirspeed, 30.0f);
	EXPECT_FLOAT_EQ(behavior->m_VerticalVelocity, 1.5f);
	EXPECT_FALSE(behavior->m_EnableHover);
}

// The pads' test jetpack turns the checks on and has its own warning effect
TEST_F(JetPackBehaviorTests, ThePadJetpackTurnsTheChecksOn) {
	const auto behavior = Load(PAD_JETPACK);
	EXPECT_FALSE(behavior->m_BypassChecks);
	EXPECT_EQ(behavior->m_WarningEffectID, 7094);
	EXPECT_FLOAT_EQ(behavior->m_Airspeed, 10.0f);
	EXPECT_FLOAT_EQ(behavior->m_VerticalVelocity, 0.4f);
}
