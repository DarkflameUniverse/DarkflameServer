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

// Live: a buff's own AddBuff has no addedBy, apply_on_teammates is kept and the construction carries it
TEST_F(BuffComponentTest, OwnBuffHasNoAddedByAndKeepsApplyOnTeammates) {
	constexpr LWOOBJID caster = 0x1000000000000001LL;
	const auto sent = AddBuffs([&] {
		buffs->ApplyBuff(10, 60.0f, caster, false, false, true, false, true, false, false, false, true);
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_FALSE(sent[0].bAddedByTeammate);
	EXPECT_TRUE(sent[0].bApplyOnTeammates);
	EXPECT_EQ(sent[0].i64AddedBy, LWOOBJID_EMPTY);

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs{}; uint32_t count{}, id{}; bool hasTime{}; uint32_t ms{};
	ASSERT_TRUE(construction.Read(hasBuffs) && hasBuffs);
	ASSERT_TRUE(construction.Read(count) && count == 1u);
	ASSERT_TRUE(construction.Read(id) && construction.Read(hasTime) && hasTime && construction.Read(ms));
	EXPECT_EQ(id, 10u);
	bool flags[8]{};
	for (auto& flag : flags) ASSERT_TRUE(construction.Read(flag));
	bool addedByTeammate{}, applyOnTeammates{};
	ASSERT_TRUE(construction.Read(addedByTeammate) && construction.Read(applyOnTeammates));
	EXPECT_FALSE(addedByTeammate);
	EXPECT_TRUE(applyOnTeammates);
}

// A teammate's copy names its source, in the AddBuff and in the construction
TEST_F(BuffComponentTest, TeammateCopyNamesItsSource) {
	constexpr LWOOBJID caster = 0x1000000000000001LL;
	const auto sent = AddBuffs([&] {
		buffs->ApplyBuff(10, 60.0f, caster, false, false, true, false, true, false, false, false, false, true);
	});
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_TRUE(sent[0].bAddedByTeammate);
	EXPECT_FALSE(sent[0].bApplyOnTeammates);
	EXPECT_EQ(sent[0].i64AddedBy, caster);

	RakNet::BitStream construction;
	buffs->Serialize(construction, true);
	bool hasBuffs{}; uint32_t count{}, id{}; bool hasTime{}; uint32_t ms{};
	ASSERT_TRUE(construction.Read(hasBuffs) && construction.Read(count) && construction.Read(id));
	ASSERT_TRUE(construction.Read(hasTime) && construction.Read(ms));
	bool flags[8]{};
	for (auto& flag : flags) ASSERT_TRUE(construction.Read(flag));
	bool addedByTeammate{}, applyOnTeammates{};
	LWOOBJID addedBy{};
	ASSERT_TRUE(construction.Read(addedByTeammate) && construction.Read(applyOnTeammates) && construction.Read(addedBy));
	EXPECT_TRUE(addedByTeammate);
	EXPECT_EQ(addedBy, caster);
}
