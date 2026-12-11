// The modular platformer prototype's server scripts (scripts\ai\WILD\L_GP_*.lua)
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CombatMessages.h"
#include "ControllablePhysicsComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "ai/WILD/GpPiece.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {
	// Records the notifies an object hears, as a control would
	class NotifyRecorder : public CppScripts::Script {
	public:
		struct Heard {
			std::string name;
			LWOOBJID sender;
		};
		std::vector<Heard> heard;

		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&NotifyRecorder::OnNotifyObject>();
		}
		void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
			heard.push_back({ GeneralUtils::UTF16ToWTF8(event.msg.name), event.sender ? event.sender->GetObjectID() : LWOOBJID_EMPTY });
		}
	};

	constexpr const char* PIECE_SCRIPTS[][4] = {
		// script, group, timer, notify
		{ "scripts\\ai\\WILD\\L_GP_pad_01.lua", "GP_Pad", "PadNotify", "padloaded" },
		{ "scripts\\ai\\WILD\\L_GP_blockers_01.lua", "GP_Blocker", "BlockerNotify", "blockerloaded" },
		{ "scripts\\ai\\WILD\\L_GP_climbers_01.lua", "GP_Climb", "ClimberNotify", "climberloaded" },
		{ "scripts\\ai\\WILD\\L_GP_vine_01.lua", "GP_Bounce", "BounceNotify", "bounceloaded" },
		{ "scripts\\ai\\WILD\\L_GP_springpad_01.lua", "GP_Bounce", "BounceNotify", "bounceloaded" },
		{ "scripts\\ai\\WILD\\L_GP_fan.lua", "GP_Bounce", "BounceNotify", "bounceloaded" },
		{ "scripts\\ai\\WILD\\L_GP_crate.lua", "GP_Misc", "MiscNotify", "miscloaded" },
		{ "scripts\\ai\\WILD\\L_GP_blue-tele.lua", "GP_Misc", "MiscNotify", "miscloaded" },
		{ "scripts\\ai\\WILD\\L_GP_orange-tele.lua", "GP_Misc", "MiscNotify", "miscloaded" },
		{ "scripts\\ai\\WILD\\L_GP_fire-trap.lua", "GP_Trap", "TrapNotify", "traploaded" },
		{ "scripts\\ai\\WILD\\L_GP_spike-trap.lua", "GP_Trap", "TrapNotify", "traploaded" },
		{ "scripts\\ai\\WILD\\L_GP_allpad_01.lua", "GP_ALL", "BlockerNotify", "totalloaded" },
		{ "scripts\\ai\\WILD\\L_GP_allvine_01.lua", "GP_ALL", "AllNotify", "totalloaded" },
		{ "scripts\\ai\\WILD\\L_GP_allspringpad_01.lua", "GP_ALL", "AllNotify", "totalloaded" },
		{ "scripts\\ai\\WILD\\L_GP_allfan.lua", "GP_ALL", "AllNotify", "totalloaded" },
	};
}

class GpPrototypeScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		// The objects are made from an empty CDClient: no components of their own
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	void TearDown() override { TearDownDependencies(); }

	LWOOBJID nextID = 288300744895920000;

	Entity* Make(const LOT lot, CppScripts::Script* script, const NiPoint3& pos = NiPoint3Constant::ZERO) {
		auto objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = pos;
		auto* const entity = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, nextID++);
		if (script) entity->AddComponent<ScriptComponent>(-1, "", false)->SetScript(script);
		return entity;
	}

	Entity* MakePlayer(const NiPoint3& velocity) {
		auto* const player = Make(1, nullptr);
		player->AddComponent<ControllablePhysicsComponent>(-1)->SetVelocity(velocity);
		return player;
	}

	static void FireTimer(Entity& entity, const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		entity.HandleMsg(timer);
	}

	// The packet a knockback of the target with the vector sends
	static std::vector<uint8_t> KnockbackBytes(const LWOOBJID target, const NiPoint3& vector) {
		auto* const mock = static_cast<dServerMock*>(Game::server);
		mock->ClearSentPackets();
		GameMessages::Knockback knockback;
		knockback.target = target;
		knockback.vector = vector;
		knockback.Send(UNASSIGNED_SYSTEM_ADDRESS);
		auto bytes = mock->GetSentPackets().back().bytes;
		mock->ClearSentPackets();
		return bytes;
	}

	static bool Sent(const std::vector<CapturedPacket>& sent, const std::vector<uint8_t>& bytes) {
		return std::ranges::any_of(sent, [&](const CapturedPacket& packet) { return packet.bytes == bytes; });
	}
};

// Every piece: at startup a 0.2 second timer, at its end the piece tells the first object of its group that it loaded
TEST_F(GpPrototypeScriptsTest, PiecesTellTheirControlTheyLoaded) {
	for (const auto& [scriptName, group, timer, notify] : PIECE_SCRIPTS) {
		SCOPED_TRACE(scriptName);
		NotifyRecorder recorder;
		auto* const control = Make(5899, &recorder);
		control->AddToGroup(group);
		auto* const piece = Make(5851, nullptr);
		auto* const script = CppScripts::GetScript(piece, scriptName);
		ASSERT_NE(script, CppScripts::GetInvalidScript());
		piece->AddComponent<ScriptComponent>(-1, "", false)->SetScript(script);
		script->OnStartup(piece);
		piece->Update(0.0f);
		EXPECT_TRUE(piece->HasTimer(timer));
		FireTimer(*piece, "OtherTimer");
		EXPECT_TRUE(recorder.heard.empty());
		FireTimer(*piece, timer);
		ASSERT_EQ(recorder.heard.size(), 1u);
		EXPECT_EQ(recorder.heard[0].name, notify);
		EXPECT_EQ(recorder.heard[0].sender, piece->GetObjectID());
		Game::entityManager->DestroyEntity(control);
		Game::entityManager->DestroyEntity(piece);
		Game::entityManager->UpdateEntities(0.0f);
	}
}

// A piece without its control still starts its timer (the original script errors at its end: nothing happens), but
// L_GP_allpad_01 starts none
TEST_F(GpPrototypeScriptsTest, PieceWithoutControl) {
	auto* const pad = Make(5851, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_pad_01.lua"));
	pad->GetScript()->OnStartup(pad);
	pad->Update(0.0f);
	EXPECT_TRUE(pad->HasTimer("PadNotify"));
	FireTimer(*pad, "PadNotify");

	auto* const allPad = Make(5942, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_allpad_01.lua"));
	allPad->GetScript()->OnStartup(allPad);
	allPad->Update(0.0f);
	EXPECT_FALSE(allPad->HasTimer("BlockerNotify"));
}

// The bouncers knock the toucher up, keeping its horizontal speed (the fan's divided by 1.5)
TEST_F(GpPrototypeScriptsTest, BouncersKnockUp) {
	const struct { const char* script; NiPoint3 expected; } cases[] = {
		{ "scripts\\ai\\WILD\\L_GP_springpad_01.lua", { 6.0f, 30.0f, -3.0f } },
		{ "scripts\\ai\\WILD\\L_GP_allspringpad_01.lua", { 6.0f, 30.0f, -3.0f } },
		{ "scripts\\ai\\WILD\\L_ALL_springpad_01.lua", { 6.0f, 30.0f, -3.0f } },
		{ "scripts\\ai\\WILD\\L_GP_fan.lua", { 4.0f, 30.0f, -2.0f } },
		{ "scripts\\ai\\WILD\\L_GP_allfan.lua", { 0.0f, 40.0f, 0.0f } },
	};
	auto* const player = MakePlayer({ 6.0f, -1.0f, -3.0f });
	auto* const mock = static_cast<dServerMock*>(Game::server);
	for (const auto& [scriptName, expected] : cases) {
		SCOPED_TRACE(scriptName);
		auto* const pad = Make(5852, CppScripts::GetScript(nullptr, scriptName));
		const auto bytes = KnockbackBytes(player->GetObjectID(), expected);
		GameMessages::CollisionPhantom collision;
		collision.other = player;
		pad->HandleMsg(collision);
		EXPECT_TRUE(Sent(mock->GetSentPackets(), bytes));
		mock->ClearSentPackets();
	}
}

// L_GP_allfan: leaving its volume knocks up by 20 with the toucher's speed
TEST_F(GpPrototypeScriptsTest, AllFanLetsGoWithSpeed) {
	auto* const player = MakePlayer({ 6.0f, -1.0f, -3.0f });
	auto* const fan = Make(5944, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_allfan.lua"));
	const auto bytes = KnockbackBytes(player->GetObjectID(), { 6.0f, 20.0f, -3.0f });
	GameMessages::OffCollisionPhantom off;
	off.other = player;
	fan->HandleMsg(off);
	EXPECT_TRUE(Sent(static_cast<dServerMock*>(Game::server)->GetSentPackets(), bytes));
}

// L_GP_crate: pushed by a tenth of the pusher's horizontal speed
TEST_F(GpPrototypeScriptsTest, CrateIsPushed) {
	auto* const player = MakePlayer({ 20.0f, 5.0f, -10.0f });
	auto* const crate = Make(5884, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_crate.lua"), { 1.0f, 2.0f, 3.0f });
	crate->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition({ 1.0f, 2.0f, 3.0f });
	GameMessages::CollisionPhantom collision;
	collision.other = player;
	crate->HandleMsg(collision);
	EXPECT_EQ(crate->GetPosition(), NiPoint3(3.0f, 2.0f, 2.0f));
}

// The piece remembers its control per object (two pieces on one script, two controls)
TEST_F(GpPrototypeScriptsTest, PieceStateIsPerObject) {
	auto* const script = CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_pad_01.lua");
	NotifyRecorder first;
	auto* const control = Make(5899, &first);
	control->AddToGroup("GP_Pad");
	auto* const a = Make(5851, script);
	script->OnStartup(a);
	control->RemoveFromGroup("GP_Pad");
	NotifyRecorder second;
	auto* const other = Make(5899, &second);
	other->AddToGroup("GP_Pad");
	auto* const b = Make(5851, script);
	script->OnStartup(b);
	FireTimer(*a, "PadNotify");
	FireTimer(*b, "PadNotify");
	ASSERT_EQ(first.heard.size(), 1u);
	ASSERT_EQ(second.heard.size(), 1u);
	EXPECT_EQ(first.heard[0].sender, a->GetObjectID());
	EXPECT_EQ(second.heard[0].sender, b->GetObjectID());
}
