#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BuffComponent.h"
#include "CDClientDatabase.h"
#include "CombatMessages.h"
#include "Entity.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "PacketTestUtils.h"

class BuffComponentTest : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> target;
	BuffComponent* buffs{};

	void SetUp() override {
		SetUpDependencies();
		if (!CDClientDatabase::isConnected) CDClientDatabase::Connect(":memory:");
		// No rows: buffs without parameters (no effects, no FX)
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS BuffParameters (BuffID INTEGER, ParameterName TEXT, NumberValue REAL, StringValue TEXT, EffectID INTEGER);");
		target = std::make_unique<Entity>(0x0102030405060708LL, info);
		buffs = target->AddComponent<BuffComponent>(-1);
	}

	void TearDown() override {
		target.reset();
		TearDownDependencies();
	}

	std::vector<GameMessages::AddBuff> AddBuffs(const std::function<void()>& send) {
		return GameMessageTestUtils::SentGameMessages<GameMessages::AddBuff>(PacketTestUtils::Capture(send));
	}
};

// Live sent buff 33's 1.5 s as 1500 ms; whole seconds only would make it 1000
TEST_F(BuffComponentTest, AddBuffKeepsFractionsOfASecond) {
	EXPECT_EQ(BuffComponent::DurationMs(1.5f), 1500u);
	EXPECT_EQ(BuffComponent::DurationMs(60.0f), 60000u);
	EXPECT_EQ(BuffComponent::DurationMs(0.0f), 0u);
	EXPECT_EQ(BuffComponent::DurationMs(-1.0f), 0u);

	const auto sent = AddBuffs([&] { buffs->ApplyBuff(33, 1.5f, LWOOBJID_EMPTY); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].uiDurationMS, 1500u);
}
