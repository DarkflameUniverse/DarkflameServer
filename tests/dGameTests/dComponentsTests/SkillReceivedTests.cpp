#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Behavior.h"
#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDObjectSkillsTable.h"
#include "CDSkillBehaviorTable.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PossessableComponent.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "SkillComponent.h"
#include "SkillMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// A behavior that waits for one client sync (handle 7) and counts the syncs it gets
	class WaitsForClientSync final : public Behavior {
	public:
		static constexpr uint32_t SYNC_HANDLE = 7;
		int syncs = 0;

		explicit WaitsForClientSync(const uint32_t behaviorId) : Behavior(behaviorId) {}

		void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override {
			context->RegisterSyncBehavior(SYNC_HANDLE, this, branch, 10.0f);
		}

		void Sync(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override { ++syncs; }
	};
}

// The skill messages a client sends are handled by the SkillComponent of the object they are for, and a client's
// only for its own player or the object that player possesses.
class SkillReceivedTests : public GameDependenciesTest {
protected:
	static constexpr uint32_t BEHAVIOR_ID = 990002;
	static constexpr uint32_t SKILL_ID = 990003;
	static constexpr uint32_t OTHER_SKILL_ID = 990004; // a skill none of the test objects has
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID VEHICLE = 0x1000000000000010LL;
	static constexpr LWOOBJID NPC = 0x1000000000000020LL;

	WaitsForClientSync* behavior = nullptr;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other; // another player
	std::unique_ptr<Entity> vehicle;
	std::unique_ptr<Entity> npc;
	SkillComponent* skills{};
	SkillComponent* npcSkills{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillBehavior (skillID INTEGER, behaviorID INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		behavior = new WaitsForClientSync(BEHAVIOR_ID);
		CDSkillBehavior entry{};
		entry.skillID = SKILL_ID;
		entry.behaviorID = BEHAVIOR_ID;
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().insert_or_assign(SKILL_ID, entry);
		entry.skillID = OTHER_SKILL_ID;
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().insert_or_assign(OTHER_SKILL_ID, entry);
		// The test objects' own skill (ObjectSkills of their LOT): a client may start it for them
		CDClientManager::GetEntriesMutable<CDObjectSkillsTable>().push_back({ static_cast<uint32_t>(info.lot), SKILL_ID, 0, 0 });

		player = std::make_unique<Entity>(PLAYER, info);
		skills = player->AddComponent<SkillComponent>(-1);
		other = std::make_unique<Entity>(PLAYER + 1, info);
		other->AddComponent<SkillComponent>(-1);
		vehicle = std::make_unique<Entity>(VEHICLE, info);
		vehicle->AddComponent<SkillComponent>(-1);
		vehicle->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
		npc = std::make_unique<Entity>(NPC, info);
		npcSkills = npc->AddComponent<SkillComponent>(-1);
		for (auto* const entity : { player.get(), other.get(), vehicle.get(), npc.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { PLAYER, PLAYER + 1, VEHICLE, NPC }) Game::entityManager->_removeEntity(id);
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().erase(SKILL_ID);
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().erase(OTHER_SKILL_ID);
		std::erase_if(CDClientManager::GetEntriesMutable<CDObjectSkillsTable>(), [](const CDObjectSkills& entry) { return entry.skillID == SKILL_ID; });
		player.reset();
		other.reset();
		vehicle.reset();
		npc.reset();
		Behavior::Cache.erase(BEHAVIOR_ID);
		delete behavior;
		TearDownDependencies();
	}

	// Delivers a message to target as a client at the player's address sending it as `sender`, the way Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	static GameMessages::StartSkill Start(const uint32_t handle) {
		GameMessages::StartSkill start;
		start.skillID = SKILL_ID;
		start.uiSkillHandle = handle;
		start.optionalOriginatorID = PLAYER;
		start.sBitStream = std::string(40, '\x01'); // behavior data longer than a short string
		return start;
	}
};

// The cast reaches the player's skill component, runs the skill and is echoed to every other client
TEST_F(SkillReceivedTests, StartSkillRunsTheSkillAndEchoesIt) {
	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(Start(5), *player, player.get())); });
	EXPECT_TRUE(skills->IsSkillPending(5));
	const auto echoes = SentGameMessages<GameMessages::EchoStartSkill>(sent);
	ASSERT_EQ(echoes.size(), 1u);
	EXPECT_EQ(echoes[0].target, PLAYER);
	EXPECT_EQ(echoes[0].skillID, SKILL_ID);
	EXPECT_EQ(echoes[0].uiSkillHandle, 5u);
	EXPECT_EQ(echoes[0].sBitStream, std::string(40, '\x01'));
}

// A client's start of a skill its object does not have is not cast or echoed, and neither are the syncs for its
// handle; the next start of a skill it has may use the handle again
TEST_F(SkillReceivedTests, StartSkillOfASkillTheObjectDoesNotHaveIsNotCast) {
	auto start = Start(5);
	start.skillID = OTHER_SKILL_ID;
	auto sent = Capture([&] { EXPECT_TRUE(Deliver(start, *player, player.get())); });
	EXPECT_FALSE(skills->IsSkillPending(5));
	EXPECT_TRUE(skills->IsSkippedClientHandle(5));
	EXPECT_TRUE(sent.empty());

	GameMessages::SyncSkill sync;
	sync.uiSkillHandle = 5;
	sync.uiBehaviorHandle = WaitsForClientSync::SYNC_HANDLE;
	sent = Capture([&] { EXPECT_TRUE(Deliver(sync, *player, player.get())); });
	EXPECT_EQ(behavior->syncs, 0);
	EXPECT_TRUE(sent.empty());

	ASSERT_TRUE(Deliver(Start(5), *player, player.get()));
	EXPECT_TRUE(skills->IsSkillPending(5));
	EXPECT_FALSE(skills->IsSkippedClientHandle(5));
}

// A script cast a use allowed: the client may start it once, at one of the targets it names; the client is told nothing
TEST_F(SkillReceivedTests, AllowedScriptCastStartsOnceAtItsTarget) {
	constexpr LWOOBJID BUTTON = 0x1000000000000030LL;
	auto start = Start(5);
	start.skillID = OTHER_SKILL_ID;
	start.optionalTargetID = BUTTON;

	const auto told = Capture([&] { skills->AllowScriptCast(OTHER_SKILL_ID, { BUTTON }); });
	EXPECT_TRUE(told.empty());
	EXPECT_TRUE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, BUTTON));
	EXPECT_FALSE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, NPC));
	EXPECT_FALSE(skills->IsScriptCastAllowed(SKILL_ID, BUTTON));

	// At another target it is not cast, and the allowance stays
	auto elsewhere = start;
	elsewhere.uiSkillHandle = 4;
	elsewhere.optionalTargetID = NPC;
	ASSERT_TRUE(Deliver(elsewhere, *player, player.get()));
	EXPECT_TRUE(skills->IsSkippedClientHandle(4));
	EXPECT_TRUE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, BUTTON));

	const auto sent = Capture([&] { ASSERT_TRUE(Deliver(start, *player, player.get())); });
	EXPECT_TRUE(skills->IsSkillPending(5));
	EXPECT_FALSE(skills->IsSkippedClientHandle(5));
	EXPECT_EQ(SentGameMessages<GameMessages::EchoStartSkill>(sent).size(), 1u);
	EXPECT_FALSE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, BUTTON));

	// Used up: the next start is not cast
	start.uiSkillHandle = 6;
	ASSERT_TRUE(Deliver(start, *player, player.get()));
	EXPECT_TRUE(skills->IsSkippedClientHandle(6));

	// A new allowance replaces the one the skill had; none without a target
	skills->AllowScriptCast(OTHER_SKILL_ID, { BUTTON });
	skills->AllowScriptCast(OTHER_SKILL_ID, { NPC });
	EXPECT_FALSE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, BUTTON));
	EXPECT_TRUE(skills->IsScriptCastAllowed(OTHER_SKILL_ID, NPC));
	skills->AllowScriptCast(SKILL_ID, {});
	EXPECT_FALSE(skills->IsScriptCastAllowed(SKILL_ID, NPC));
}

// The server's own starts are not limited to the list
TEST_F(SkillReceivedTests, AServerStartOfAnySkillIsCast) {
	GameMessages::Received<GameMessages::StartSkill> start;
	static_cast<GameMessages::StartSkill&>(start) = Start(6);
	start.skillID = OTHER_SKILL_ID;
	start.target = PLAYER;
	start.Handle(*player, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_TRUE(skills->IsSkillPending(6));
}

// The dispatcher's Received<StartSkill> hands the cast to the component too (a send by the server needs no sender)
TEST_F(SkillReceivedTests, ReceivedStartSkillReachesTheComponent) {
	GameMessages::Received<GameMessages::StartSkill> start;
	static_cast<GameMessages::StartSkill&>(start) = Start(6);
	start.target = PLAYER;
	start.Handle(*player, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_TRUE(skills->IsSkillPending(6));
}

// A start with a handle still in progress is dropped, as before
TEST_F(SkillReceivedTests, StartSkillWithAPendingHandleIsDropped) {
	ASSERT_TRUE(Deliver(Start(5), *player, player.get()));
	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(Start(5), *player, player.get())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::EchoStartSkill>(sent).empty());
}

TEST_F(SkillReceivedTests, StartSkillForTheVehicleThePlayerPossessesIsHandled) {
	EXPECT_TRUE(Deliver(Start(5), *vehicle, player.get()));
	EXPECT_TRUE(vehicle->GetComponent<SkillComponent>()->IsSkillPending(5));
}

// A cast by the mount the player rides comes from the rider's client, so its echo goes to every client but that one
TEST_F(SkillReceivedTests, AMountsCastIsEchoedToEveryClientButItsRiders) {
	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(Start(5), *vehicle, player.get())); });
	size_t echoes = 0;
	for (const auto& packet : sent) {
		if (SentGameMessages<GameMessages::EchoStartSkill>({ packet }).empty()) continue;
		++echoes;
		EXPECT_TRUE(packet.broadcast);
		EXPECT_EQ(packet.sysAddr, ClientAddress());
	}
	EXPECT_EQ(echoes, 1u);
}

TEST_F(SkillReceivedTests, StartSkillFromAnotherPlayerOrForAnotherObjectDoesNothing) {
	auto sent = Capture([&] { EXPECT_FALSE(Deliver(Start(5), *player, other.get())); });
	EXPECT_FALSE(skills->IsSkillPending(5));
	EXPECT_TRUE(sent.empty());

	EXPECT_FALSE(Deliver(Start(5), *npc, player.get())); // not theirs to control
	EXPECT_FALSE(npcSkills->IsSkillPending(5));
	EXPECT_FALSE(Deliver(Start(5), *player, nullptr)); // an address with no player
	EXPECT_FALSE(skills->IsSkillPending(5));
}

TEST_F(SkillReceivedTests, SyncSkillFeedsTheSkillAndEchoesIt) {
	ASSERT_TRUE(Deliver(Start(5), *player, player.get()));
	GameMessages::SyncSkill sync;
	sync.uiSkillHandle = 5;
	sync.uiBehaviorHandle = WaitsForClientSync::SYNC_HANDLE;
	sync.sBitStream = std::string(40, '\x02');
	sync.bDone = true;
	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(sync, *player, player.get())); });
	EXPECT_EQ(behavior->syncs, 1);
	const auto echoes = SentGameMessages<GameMessages::EchoSyncSkill>(sent);
	ASSERT_EQ(echoes.size(), 1u);
	EXPECT_EQ(echoes[0].target, PLAYER);
	EXPECT_EQ(echoes[0].uiSkillHandle, 5u);
	EXPECT_EQ(echoes[0].uiBehaviorHandle, WaitsForClientSync::SYNC_HANDLE);
	EXPECT_TRUE(echoes[0].bDone);
	EXPECT_EQ(echoes[0].sBitStream, std::string(40, '\x02'));
}

TEST_F(SkillReceivedTests, SyncSkillFromAnotherPlayerOrForAnotherObjectDoesNothing) {
	ASSERT_TRUE(Deliver(Start(5), *player, player.get()));
	GameMessages::SyncSkill sync;
	sync.uiSkillHandle = 5;
	sync.uiBehaviorHandle = WaitsForClientSync::SYNC_HANDLE;
	const auto sent = Capture([&] {
		EXPECT_FALSE(Deliver(sync, *player, other.get()));
		EXPECT_FALSE(Deliver(sync, *npc, player.get()));
		});
	EXPECT_EQ(behavior->syncs, 0);
	EXPECT_TRUE(skills->IsSkillPending(5));
	EXPECT_TRUE(SentGameMessages<GameMessages::EchoSyncSkill>(sent).empty());
}

TEST_F(SkillReceivedTests, ProjectileImpactIsHandledOnlyForTheSendersObjects) {
	GameMessages::RequestServerProjectileImpact impact;
	impact.sBitStream = std::string(8, '\0');
	EXPECT_TRUE(Deliver(impact, *player, player.get()));
	EXPECT_FALSE(Deliver(impact, *player, other.get()));
	EXPECT_FALSE(Deliver(impact, *npc, player.get()));
}

// A caster the server sees as dead has its skill ended; a living one is left alone
TEST_F(SkillReceivedTests, CasterDeadEndsTheSkillOfADeadCaster) {
	auto* const destroyable = npc->AddComponent<DestroyableComponent>(-1);
	RakNet::BitStream empty;
	ASSERT_TRUE(npcSkills->CastPlayerSkill(BEHAVIOR_ID, 9, empty, LWOOBJID_EMPTY));
	GameMessages::CasterDead dead;
	dead.i64Caster = NPC;
	dead.uiSkillHandle = 9;

	EXPECT_TRUE(Deliver(dead, *player, player.get()));
	EXPECT_TRUE(npcSkills->IsSkillPending(9)); // not dead yet

	destroyable->SetIsDead(true);
	EXPECT_TRUE(Deliver(dead, *player, player.get()));
	EXPECT_FALSE(npcSkills->IsSkillPending(9));
}

// The first skill the player picks fixes the invisible items once
TEST_F(SkillReceivedTests, SelectSkillClearsTheFirstTimeFlagOfTheSender) {
	player->SetVar<bool>(u"dlu_first_time_load", true);
	EXPECT_FALSE(Deliver(GameMessages::SelectSkill{}, *player, other.get()));
	EXPECT_TRUE(player->GetVar<bool>(u"dlu_first_time_load"));
	EXPECT_TRUE(Deliver(GameMessages::SelectSkill{}, *player, player.get()));
	EXPECT_FALSE(player->GetVar<bool>(u"dlu_first_time_load"));
}

// An emote is shown to everyone as played by the player that sent it, and by nobody else
TEST_F(SkillReceivedTests, PlayEmoteIsBroadcastForTheSender) {
	GameMessages::PlayEmote emote;
	emote.emoteID = 5;
	auto sent = Capture([&] { EXPECT_FALSE(Deliver(emote, *player, other.get())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::EmotePlayed>(sent).empty());
	sent = Capture([&] { EXPECT_FALSE(Deliver(emote, *npc, player.get())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::EmotePlayed>(sent).empty());

	sent = Capture([&] { EXPECT_TRUE(Deliver(emote, *player, player.get())); });
	const auto played = SentGameMessages<GameMessages::EmotePlayed>(sent);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].target, PLAYER);
	EXPECT_EQ(played[0].emoteID, 5);
	EXPECT_TRUE(sent[0].broadcast);
}

TEST_F(SkillReceivedTests, PlayEmoteZeroIsIgnored) {
	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(GameMessages::PlayEmote{}, *player, player.get())); });
	EXPECT_TRUE(sent.empty());
}

namespace {
	class EmoteProbe final : public CppScripts::Script {
	public:
		int heard = 0;
		int32_t lastEmote = 0;
		Entity* lastBy{};
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&EmoteProbe::OnEmoteReceived>();
		}
		void OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg) {
			++heard;
			lastEmote = msg.emoteID;
			lastBy = Game::entityManager->GetEntity(msg.senderID);
		}
	};
}

// An emote played at an object reaches its script through its script component, with the object that played it
TEST_F(SkillReceivedTests, EmoteReceivedReachesTheScript) {
	EmoteProbe script;
	npc->AddComponent<ScriptComponent>(-1)->SetScript(&script);
	GameMessages::EmoteReceived received;
	received.senderID = PLAYER;
	received.emoteID = 356;
	EXPECT_TRUE(npc->HandleMsg(received));
	EXPECT_EQ(script.heard, 1);
	EXPECT_EQ(script.lastEmote, 356);
	EXPECT_EQ(script.lastBy, player.get());
}
