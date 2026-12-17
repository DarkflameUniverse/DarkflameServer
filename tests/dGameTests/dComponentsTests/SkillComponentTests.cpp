#include "GameDependencies.h"

#include "Behavior.h"
#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "CDClientManager.h"
#include "CDSkillBehaviorTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "SkillComponent.h"
#include "SkillMessages.h"

#include <gtest/gtest.h>

namespace {
	// A behavior that waits for one client sync (handle 7) and counts the syncs it gets
	class WaitsForSync final : public Behavior {
	public:
		static constexpr uint32_t SYNC_HANDLE = 7;
		int syncs = 0;

		explicit WaitsForSync(const uint32_t behaviorId) : Behavior(behaviorId) {}

		void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override {
			context->RegisterSyncBehavior(SYNC_HANDLE, this, branch, 10.0f);
		}

		void Sync(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override { ++syncs; }
	};
}

class SkillComponentTests : public GameDependenciesTest {
protected:
	static constexpr uint32_t BEHAVIOR_ID = 990001;
	WaitsForSync* behavior = nullptr;

	void SetUp() override {
		SetUpDependencies();
		behavior = new WaitsForSync(BEHAVIOR_ID);
	}

	void TearDown() override {
		Behavior::Cache.erase(BEHAVIOR_ID);
		delete behavior;
		TearDownDependencies();
	}
};

// LWOSkillComponent::msgStartSkill: a start whose skill handle still waits on syncs is logged and dropped;
// once its behaviors are synced the handle can start a skill again.
TEST_F(SkillComponentTests, StartWithAPendingSkillHandleIsDropped) {
	Entity caster(30, info);
	auto* const skills = caster.AddComponent<SkillComponent>(-1);
	RakNet::BitStream empty;

	EXPECT_TRUE(skills->CastPlayerSkill(BEHAVIOR_ID, 5, empty, LWOOBJID_EMPTY));
	EXPECT_TRUE(skills->IsSkillPending(5));
	EXPECT_FALSE(skills->CastPlayerSkill(BEHAVIOR_ID, 5, empty, LWOOBJID_EMPTY));
	EXPECT_TRUE(skills->CastPlayerSkill(BEHAVIOR_ID, 6, empty, LWOOBJID_EMPTY)); // another handle is free

	skills->SyncPlayerSkill(5, WaitsForSync::SYNC_HANDLE, empty);
	EXPECT_EQ(behavior->syncs, 1); // the dropped start registered no second sync
	EXPECT_FALSE(skills->IsSkillPending(5));
	EXPECT_TRUE(skills->CastPlayerSkill(BEHAVIOR_ID, 5, empty, LWOOBJID_EMPTY));
}

// LWOSkillComponent::MsgSyncSkill: a sync for a dead caster ends that behavior without running it.
TEST_F(SkillComponentTests, DeadCastersSyncIsDroppedUnrun) {
	Entity caster(31, info);
	auto* const destroyable = caster.AddComponent<DestroyableComponent>(-1);
	auto* const skills = caster.AddComponent<SkillComponent>(-1);
	RakNet::BitStream empty;

	ASSERT_TRUE(skills->CastPlayerSkill(BEHAVIOR_ID, 1, empty, LWOOBJID_EMPTY));
	destroyable->SetIsDead(true);
	skills->SyncPlayerSkill(1, WaitsForSync::SYNC_HANDLE, empty);
	EXPECT_EQ(behavior->syncs, 0);
	EXPECT_FALSE(skills->IsSkillPending(1));

	destroyable->SetIsDead(false);
	ASSERT_TRUE(skills->CastPlayerSkill(BEHAVIOR_ID, 2, empty, LWOOBJID_EMPTY));
	skills->SyncPlayerSkill(2, WaitsForSync::SYNC_HANDLE, empty);
	EXPECT_EQ(behavior->syncs, 1);
}

// LWOSkillComponent::msgStartSkill: cast types 1 and 2 start no cooldown, and a cooldown group already
// running keeps its time left.
TEST_F(SkillComponentTests, CooldownsFollowTheClient) {
	CDSkillBehavior shortSkill{};
	shortSkill.skillID = 394;
	shortSkill.cooldowngroup = 17;
	shortSkill.cooldown = 5.0f;
	CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>()[394] = shortSkill;
	CDSkillBehavior longSkill = shortSkill;
	longSkill.skillID = 395;
	longSkill.cooldown = 30.0f;
	CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>()[395] = longSkill;

	auto playerInfo = info;
	playerInfo.lot = 1;
	Entity player(32, playerInfo);
	Character character(1, nullptr);
	SystemAddress address;
	address.binaryAddress = 0x0100007f;
	address.port = 2003;
	player.AddComponent<CharacterComponent>(-1, &character, address);
	ASSERT_TRUE(player.IsPlayer());
	auto* const skills = player.AddComponent<SkillComponent>(-1);
	RakNet::BitStream empty;

	ASSERT_TRUE(skills->CastPlayerSkill(0, 1, empty, LWOOBJID_EMPTY, 394, 1));
	ASSERT_TRUE(skills->CastPlayerSkill(0, 2, empty, LWOOBJID_EMPTY, 394, 2));
	EXPECT_TRUE(skills->GetCooldownGroups().empty());

	ASSERT_TRUE(skills->CastPlayerSkill(0, 3, empty, LWOOBJID_EMPTY, 394, 0));
	skills->Run(1.0f);
	ASSERT_TRUE(skills->CastPlayerSkill(0, 4, empty, LWOOBJID_EMPTY, 395, 4));
	ASSERT_EQ(skills->GetCooldownGroups().size(), 1u);
	EXPECT_FLOAT_EQ(skills->GetCooldownGroups().at(17), 4.0f);

	CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().clear();
}

// A temporary skill (a race car's weapon): its casts as the client counts them, the larger count kept, one temporary
// skill at a time, used up by casting
TEST_F(SkillComponentTests, TemporarySkillCountsItsCasts) {
	Entity car(31, info);
	auto* const skills = car.AddComponent<SkillComponent>(-1);
	const auto address = UNASSIGNED_SYSTEM_ADDRESS;

	EXPECT_EQ(skills->GetTimesCanCast(412), -1);
	skills->AddTemporarySkill(412, 3, -1.0f, address);
	EXPECT_EQ(skills->GetTimesCanCast(412), 3);
	EXPECT_TRUE(skills->IsClientSkill(412));

	// Picking up the same weapon again keeps the larger count, never adds
	skills->AddTemporarySkill(412, 2, -1.0f, address);
	EXPECT_EQ(skills->GetTimesCanCast(412), 3);

	skills->UseTemporarySkill(412);
	EXPECT_EQ(skills->GetTimesCanCast(412), 2);
	skills->AddTemporarySkill(412, 3, -1.0f, address);
	EXPECT_EQ(skills->GetTimesCanCast(412), 3);

	// Another weapon replaces it
	skills->AddTemporarySkill(428, 2, -1.0f, address);
	EXPECT_FALSE(skills->HasTemporarySkill(412));
	EXPECT_FALSE(skills->IsClientSkill(412));
	EXPECT_EQ(skills->GetTimesCanCast(428), 2);

	// The last cast takes it away; casts of other skills use nothing
	skills->UseTemporarySkill(583);
	skills->UseTemporarySkill(428);
	EXPECT_EQ(skills->GetTimesCanCast(428), 1);
	skills->UseTemporarySkill(428);
	EXPECT_FALSE(skills->HasTemporarySkill(428));
	EXPECT_FALSE(skills->IsClientSkill(428));

	// Nothing to give: no count, no time
	skills->AddTemporarySkill(428, 0, -1.0f, address);
	EXPECT_FALSE(skills->HasTemporarySkill(428));
}

// A race car's weapon goes to the client with the weapon cast type: the car fires the first of its skills of that type
// when the driver casts, so a weapon without it can never be fired
TEST_F(SkillComponentTests, TemporarySkillSendsItsCastType) {
	Entity car(33, info);
	auto* const skills = car.AddComponent<SkillComponent>(-1);
	auto* const server = static_cast<dServerMock*>(Game::server);
	const auto sentAddSkill = [server]() {
		std::vector<GameMessages::AddSkill> sent;
		for (const auto& packet : server->GetSentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != MessageType::Game::ADD_SKILL) continue;
			GameMessages::AddSkill msg;
			EXPECT_TRUE(msg.Deserialize(bitStream));
			sent.push_back(msg);
		}
		return sent;
	};

	server->ClearSentPackets();
	skills->AddTemporarySkill(428, 2, -1.0f, UNASSIGNED_SYSTEM_ADDRESS, 6);
	auto sent = sentAddSkill();
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].skillID, 428u);
	EXPECT_EQ(sent[0].castType, 6);
	EXPECT_EQ(sent[0].iTimesCanCast, 2);
	EXPECT_TRUE(sent[0].temporary);

	// Without one it is a plain skill (cast type 0)
	server->ClearSentPackets();
	skills->AddTemporarySkill(412, 3, -1.0f, UNASSIGNED_SYSTEM_ADDRESS);
	sent = sentAddSkill();
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].castType, 0);
}

// A timed temporary skill runs out
TEST_F(SkillComponentTests, TimedTemporarySkillRunsOut) {
	Entity car(32, info);
	auto* const skills = car.AddComponent<SkillComponent>(-1);
	skills->AddTemporarySkill(428, 0, 2.0f, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_TRUE(skills->HasTemporarySkill(428));
	EXPECT_EQ(skills->GetTimesCanCast(428), -1);
	skills->Run(1.5f);
	EXPECT_TRUE(skills->HasTemporarySkill(428));
	skills->Run(1.0f);
	EXPECT_FALSE(skills->HasTemporarySkill(428));
}

namespace {
	// A behavior that starts a timer for its action, under a duration (as a duration behavior's action does) or not
	class TimedAction final : public Behavior {
	public:
		float duration = 0.0f;
		int ended = 0;

		explicit TimedAction(const uint32_t behaviorId, const float duration) : Behavior(behaviorId), duration{ duration } {}

		void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override {
			branch.duration = duration;
			context->RegisterTimerBehavior(this, branch);
		}

		void Timer(BehaviorContext* context, BehaviorBranchContext branch, LWOOBJID second) override { ++ended; }
	};
}

// CancelSkillCast ends every running duration at once (its action undone) and keeps the other timers; the ended
// skill's context is dropped on the next update
TEST_F(SkillComponentTests, CancelSkillCastEndsTheDurations) {
	constexpr uint32_t LASTS = 990002;
	constexpr uint32_t OTHER = 990003;
	auto* const lasts = new TimedAction(LASTS, 10000.0f);
	auto* const other = new TimedAction(OTHER, 0.0f);
	Entity caster(33, info);
	auto* const skills = caster.AddComponent<SkillComponent>(-1);
	RakNet::BitStream empty;
	ASSERT_TRUE(skills->CastPlayerSkill(LASTS, 1, empty, LWOOBJID_EMPTY));
	ASSERT_TRUE(skills->CastPlayerSkill(LASTS, 2, empty, LWOOBJID_EMPTY));
	ASSERT_TRUE(skills->CastPlayerSkill(OTHER, 3, empty, LWOOBJID_EMPTY));

	skills->CancelSkillCast();
	EXPECT_EQ(lasts->ended, 2);
	EXPECT_EQ(other->ended, 0);
	skills->Run(0.01f);
	EXPECT_FALSE(skills->HasSkill(1));
	EXPECT_FALSE(skills->HasSkill(2));
	// The other timer runs on its own time (now: a timer without a duration has no time)
	EXPECT_EQ(other->ended, 1);
	// Nothing left to end
	skills->CancelSkillCast();
	EXPECT_EQ(lasts->ended, 2);

	Behavior::Cache.erase(LASTS);
	Behavior::Cache.erase(OTHER);
	skills->Reset();
	delete lasts;
	delete other;
}
