// The modular platformer prototype's server scripts (scripts\ai\WILD\L_GP_*.lua)
#include "GameDependencies.h"
#include "Behavior.h"
#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"

#include "CDClientDatabase.h"
#include "CombatMessages.h"
#include "ControllablePhysicsComponent.h"
#include "EffectsMessages.h"
#include "MovementMessages.h"
#include "RenderComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "SkillComponent.h"
#include "ObjectMessages.h"
#include "eObjectBits.h"
#include "eTerminateType.h"
#include "PacketTestUtils.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "ai/WILD/GpPiece.h"
#include "ai/WILD/GpControl.h"
#include "ai/WILD/GpButtons.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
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

namespace {
	const std::map<LOT, const char*> PIECE_BY_LOT = {
		{ 5851, "scripts\\ai\\WILD\\L_GP_pad_01.lua" },
		{ 5913, "scripts\\ai\\WILD\\L_GP_blockers_01.lua" },
		{ 5928, "scripts\\ai\\WILD\\L_GP_blockers_01.lua" },
		{ 5914, "scripts\\ai\\WILD\\L_GP_climbers_01.lua" },
		{ 5915, "scripts\\ai\\WILD\\L_GP_climbers_01.lua" },
		{ 5916, "scripts\\ai\\WILD\\L_GP_climbers_01.lua" },
		{ 5852, "scripts\\ai\\WILD\\L_GP_springpad_01.lua" },
		{ 5861, "scripts\\ai\\WILD\\L_GP_fan.lua" },
		{ 5875, "scripts\\ai\\WILD\\L_GP_vine_01.lua" },
		{ 5884, "scripts\\ai\\WILD\\L_GP_crate.lua" },
		{ 5895, "scripts\\ai\\WILD\\L_GP_blue-tele.lua" },
		{ 5896, "scripts\\ai\\WILD\\L_GP_orange-tele.lua" },
		{ 5917, "scripts\\ai\\WILD\\L_GP_fire-trap.lua" },
		{ 5918, "scripts\\ai\\WILD\\L_GP_spike-trap.lua" },
		{ 5942, "scripts\\ai\\WILD\\L_GP_allpad_01.lua" },
		{ 5943, "scripts\\ai\\WILD\\L_GP_allspringpad_01.lua" },
		{ 5944, "scripts\\ai\\WILD\\L_GP_allfan.lua" },
		{ 5945, "scripts\\ai\\WILD\\L_GP_allvine_01.lua" },
	};

	struct ControlCase {
		const char* script;
		LOT lot;
		const char* group;
		std::vector<LOT> spawns;
		NiPoint3 start;
		NiPoint3 step;
		const char* cancel;
		// The notifies the other controls get on use, by LOT
		std::vector<std::pair<LOT, std::string>> cancels;
	};

	const std::vector<ControlCase> CONTROL_CASES = {
		{ "scripts\\ai\\WILD\\L_GP_control-platforms.lua", 5899, "GP_Pad", std::vector<LOT>(11, 5851), { -125.31f, 185.51f, -470.0f }, { 0, 0, 5 }, "padcancel",
			{ { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5927, "blockercancel" }, { 5855, "allcancel" } } },
		{ "scripts\\ai\\WILD\\L_GP_control-blockers.lua", 5927, "GP_Blocker", { 5913, 5913, 5913, 5913, 5913, 5928, 5928, 5928, 5928, 5928 }, { -118.31f, 185.83f, -470.0f }, { 0, 0, 5 }, "blockercancel",
			{ { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5855, "allcancel" } } },
		{ "scripts\\ai\\WILD\\L_GP_control-bouncer.lua", 5900, "GP_Bounce", { 5852, 5852, 5861, 5861, 5875, 5875 }, { -111.31f, 185.23f, -470.0f }, { 0, 0, 10 }, "bouncecancel",
			{ { 5899, "padcancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5927, "blockercancel" }, { 5855, "allcancel" } } },
		{ "scripts\\ai\\WILD\\L_GP_control-traps.lua", 5926, "GP_Trap", { 5917, 5917, 5918, 5918 }, { -104.31f, 185.53f, -470.0f }, { 0, 0, 15 }, "trapcancel",
			{ { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5927, "blockercancel" }, { 5855, "allcancel" } } },
		{ "scripts\\ai\\WILD\\L_GP_control-misc.lua", 5925, "GP_Misc", { 5884, 5884, 5884, 5895, 5896 }, { -97.31f, 185.38f, -470.0f }, { 0, 0, 15 }, "misccancel",
			{ { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5926, "trapcancel" }, { 5927, "blockercancel" }, { 5855, "allcancel" } } },
		{ "scripts\\ai\\WILD\\L_GP_control-climber.lua", 5901, "GP_Climb", { 5915, 5915, 5915, 5915, 5915, 5915, 5916, 5916, 5916, 5916, 5916, 5916, 5914, 5914, 5914, 5914 }, { -90.31f, 185.94f, -470.0f }, { 0, 0, 5 }, "climbercancel",
			{ { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5927, "blockercancel" }, { 5855, "allcancel" } } },
		// The console never cancels the blockers control (5927) and sends blockercancel to its own LOT, as the original
		{ "scripts\\ai\\WILD\\L_GP_control-console.lua", 5855, "GP_ALL", { 5942, 5942, 5943, 5943, 5944, 5945, 5942, 5942 }, { -177.0f, 184.0f, -482.0f }, { 5, 0, 0 }, "allcancel",
			{ { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5855, "blockercancel" } } },
	};

	const LOT CONTROL_LOTS[] = { 5899, 5900, 5901, 5925, 5926, 5927, 5855 };
}

class GpControlScriptsTest : public GpPrototypeScriptsTest {
protected:
	std::set<LWOOBJID> driven;

	Entity* MakeControl(const ControlCase& control) {
		auto* const entity = Make(control.lot, CppScripts::GetScript(nullptr, control.script));
		entity->AddToGroup(control.group);
		entity->AddToGroup("GP_Control");
		entity->GetScript()->OnStartup(entity);
		return entity;
	}

	static void Use(Entity& control, Entity& user) {
		GameMessages::RequestUse use;
		GameMessages::RequestUseEvent event(use, user);
		ScriptComponent::Forward(control, event);
	}

	// Each new piece of the set gets its script and runs it to its notify, as it would load; returns the pieces in order
	std::vector<Entity*> Drive(const std::vector<LOT>& lots) {
		std::vector<Entity*> pieces;
		for (bool more = true; more;) {
			more = false;
			for (const auto lot : std::set<LOT>(lots.begin(), lots.end())) {
				for (auto* const piece : Game::entityManager->GetEntitiesByLOT(lot)) {
					if (driven.contains(piece->GetObjectID())) continue;
					driven.insert(piece->GetObjectID());
					pieces.push_back(piece);
					// A body to place (the pieces' own physics come from the CDClient, empty here)
					piece->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition(piece->GetDefaultPosition());
					auto* const script = CppScripts::GetScript(piece, PIECE_BY_LOT.at(lot));
					piece->AddComponent<ScriptComponent>(-1, "", false)->SetScript(script);
					script->OnStartup(piece);
					piece->Update(0.0f);
					for (const auto* timer : { "PadNotify", "BlockerNotify", "ClimberNotify", "BounceNotify", "MiscNotify", "TrapNotify", "AllNotify" }) {
						if (piece->HasTimer(timer)) FireTimer(*piece, timer);
					}
					more = true;
				}
			}
		}
		return pieces;
	}

	static void Notify(Entity& control, Entity& sender, const std::string& name) {
		control.NotifyObject(&sender, name);
	}
};

// Using a control loads its set one by one, each after the one before told it it loaded, along its offset
TEST_F(GpControlScriptsTest, UseLoadsTheSetOneByOne) {
	for (const auto& control : CONTROL_CASES) {
		SCOPED_TRACE(control.script);
		auto* const entity = MakeControl(control);
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		Use(*entity, *player);
		const auto pieces = Drive(control.spawns);
		ASSERT_EQ(pieces.size(), control.spawns.size());
		for (size_t i = 0; i < pieces.size(); i++) {
			EXPECT_EQ(pieces[i]->GetLOT(), control.spawns[i]);
			EXPECT_EQ(pieces[i]->GetPosition(), control.start + control.step * static_cast<float>(i));
		}
		EXPECT_EQ(entity->GetVar<std::vector<LWOOBJID>>(GpControl::SECTIONS).size(), control.spawns.size());
		// Again: the old set goes, a new one loads from the start
		Use(*entity, *player);
		Game::entityManager->UpdateEntities(0.0f);
		for (auto* const piece : pieces) EXPECT_EQ(Game::entityManager->GetEntity(piece->GetObjectID()), nullptr);
		const auto again = Drive(control.spawns);
		ASSERT_EQ(again.size(), control.spawns.size());
		EXPECT_EQ(again[0]->GetPosition(), control.start);
		// reset clears the set
		Notify(*entity, *player, "reset");
		Game::entityManager->UpdateEntities(0.0f);
		for (auto* const piece : again) EXPECT_EQ(Game::entityManager->GetEntity(piece->GetObjectID()), nullptr);
		EXPECT_TRUE(entity->GetVar<std::vector<LWOOBJID>>(GpControl::SECTIONS).empty());
		Game::entityManager->DestroyEntity(entity);
		Game::entityManager->DestroyEntity(player);
		Game::entityManager->UpdateEntities(0.0f);
	}
}

// Pillars spawn their pieces owned by the control; the climber's have no owner and their climbable config
TEST_F(GpControlScriptsTest, ClimberPiecesAreClimbable) {
	const auto& climber = CONTROL_CASES[5];
	auto* const entity = MakeControl(climber);
	Use(*entity, *MakePlayer(NiPoint3Constant::ZERO));
	const auto pieces = Drive(climber.spawns);
	ASSERT_EQ(pieces.size(), 16u);
	for (auto* const piece : pieces) {
		EXPECT_EQ(piece->GetSpawnerID(), LWOOBJID_EMPTY);
		// Shown by the client: a spawned object's ID
		EXPECT_TRUE(GeneralUtils::CheckBit(piece->GetObjectID(), static_cast<uint32_t>(eObjectBits::SPAWNED)));
		EXPECT_TRUE(GeneralUtils::CheckBit(piece->GetObjectID(), static_cast<uint32_t>(eObjectBits::CLIENT)));
		EXPECT_EQ(piece->GetVar<std::u16string>(u"climbable"), piece->GetLOT() == 5915 ? u"ladder" : u"wall");
	}
	auto* const platforms = MakeControl(CONTROL_CASES[0]);
	Use(*platforms, *MakePlayer(NiPoint3Constant::ZERO));
	const auto pads = Drive(CONTROL_CASES[0].spawns);
	ASSERT_FALSE(pads.empty());
	EXPECT_EQ(pads[0]->GetSpawnerID(), platforms->GetObjectID());
}

// Selected moves the next loaded piece to the place piece, Trashed 200 to its side; past the set nothing moves
TEST_F(GpControlScriptsTest, PlaceAndTrashMoveTheNextPiece) {
	const auto& traps = CONTROL_CASES[3];
	auto* const entity = MakeControl(traps);
	Use(*entity, *MakePlayer(NiPoint3Constant::ZERO));
	const auto pieces = Drive(traps.spawns);
	ASSERT_EQ(pieces.size(), 4u);
	auto* const place = Make(5853, nullptr, { 10.0f, 20.0f, 30.0f });
		place->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition({ 10.0f, 20.0f, 30.0f });
	Notify(*entity, *place, "Selected");
	EXPECT_EQ(pieces[0]->GetPosition(), NiPoint3(10.0f, 20.0f, 30.0f));
	Notify(*entity, *place, "Trashed");
	EXPECT_EQ(pieces[1]->GetPosition(), NiPoint3(-190.0f, 20.0f, 30.0f));
	Notify(*entity, *place, "Selected");
	Notify(*entity, *place, "Selected");
	EXPECT_EQ(entity->GetVar<int32_t>(GpControl::PLACE_INDEX), 5);
	Notify(*entity, *place, "Selected");
	EXPECT_EQ(entity->GetVar<int32_t>(GpControl::PLACE_INDEX), 5);
}

// Using a control tells the others by LOT to stop; one told stops loading and placing
TEST_F(GpControlScriptsTest, UseCancelsTheOthers) {
	for (const auto& control : CONTROL_CASES) {
		SCOPED_TRACE(control.script);
		std::vector<std::unique_ptr<NotifyRecorder>> recorders;
		std::vector<Entity*> others;
		for (const auto lot : CONTROL_LOTS) {
			auto& recorder = recorders.emplace_back(std::make_unique<NotifyRecorder>());
			auto* const other = Make(lot, recorder.get());
			other->AddToGroup("GP_Control");
			others.push_back(other);
		}
		auto* const entity = MakeControl(control);
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		Use(*entity, *player);
		for (size_t i = 0; i < others.size(); i++) {
			const auto expected = std::ranges::find(control.cancels, others[i]->GetLOT(), &std::pair<LOT, std::string>::first);
			if (expected == control.cancels.end()) {
				EXPECT_TRUE(recorders[i]->heard.empty()) << others[i]->GetLOT();
			} else {
				ASSERT_EQ(recorders[i]->heard.size(), 1u) << others[i]->GetLOT();
				EXPECT_EQ(recorders[i]->heard[0].name, expected->second);
			}
		}
		// Told to cancel while loading: no more pieces, none placed
		Notify(*entity, *player, control.cancel);
		EXPECT_EQ(entity->GetVar<int32_t>(GpControl::LOAD_INDEX), static_cast<int32_t>(control.spawns.size()) + 1);
		const auto pieces = Drive(control.spawns);
		EXPECT_EQ(pieces.size(), 1u);
		auto* const place = Make(5853, nullptr, { 10.0f, 20.0f, 30.0f });
		place->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition({ 10.0f, 20.0f, 30.0f });
		Notify(*entity, *place, "Selected");
		ASSERT_FALSE(pieces.empty());
		EXPECT_NE(pieces[0]->GetPosition(), NiPoint3(10.0f, 20.0f, 30.0f));
		for (auto* const other : others) Game::entityManager->DestroyEntity(other);
		Game::entityManager->DestroyEntity(entity);
		Game::entityManager->DestroyEntity(place);
		Game::entityManager->DestroyEntity(player);
		for (auto* const piece : pieces) Game::entityManager->DestroyEntity(piece);
		Game::entityManager->UpdateEntities(0.0f);
	}
}

// The console joins GP_Control and GP_ALL at startup
TEST_F(GpControlScriptsTest, ConsoleJoinsItsGroups) {
	auto* const console = Make(5855, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_control-console.lua"));
	console->GetScript()->OnStartup(console);
	const auto& groups = console->GetGroups();
	EXPECT_NE(std::ranges::find(groups, "GP_Control"), groups.end());
	EXPECT_NE(std::ranges::find(groups, "GP_ALL"), groups.end());
}

// Two controls on one script keep their own sets
TEST_F(GpControlScriptsTest, ControlStateIsPerObject) {
	auto* const a = MakeControl(CONTROL_CASES[0]);
	auto* const b = MakeControl(CONTROL_CASES[0]);
	auto* const player = MakePlayer(NiPoint3Constant::ZERO);
	Use(*a, *player);
	auto* const piece = Make(5851, nullptr);
	Notify(*a, *piece, "padloaded");
	EXPECT_EQ(a->GetVar<std::vector<LWOOBJID>>(GpControl::SECTIONS).size(), 1u);
	EXPECT_TRUE(b->GetVar<std::vector<LWOOBJID>>(GpControl::SECTIONS).empty());
	EXPECT_EQ(b->GetVar<int32_t>(GpControl::LOAD_INDEX), 1);
}

class GpButtonScriptsTest : public GpPrototypeScriptsTest {
protected:
	static void Use(Entity& button, Entity& user) {
		GameMessages::RequestUse use;
		GameMessages::RequestUseEvent event(use, user);
		ScriptComponent::Forward(button, event);
	}
};

// Place and trash tell the first object of each control group, in order
TEST_F(GpButtonScriptsTest, PlaceAndTrashTellEveryGroup) {
	const char* const groups[] = { "GP_Pad", "GP_Bounce", "GP_Climb", "GP_Misc", "GP_Trap", "GP_Blocker", "GP_ALL" };
	std::vector<std::unique_ptr<NotifyRecorder>> recorders;
	for (const auto* const group : groups) {
		auto& recorder = recorders.emplace_back(std::make_unique<NotifyRecorder>());
		Make(5899, recorder.get())->AddToGroup(group);
	}
	auto* const player = MakePlayer(NiPoint3Constant::ZERO);
	for (const auto& [script, name] : { std::pair{ "scripts\\ai\\WILD\\L_GP_place_01.lua", "Selected" }, std::pair{ "scripts\\ai\\WILD\\L_GP_trash_01.lua", "Trashed" } }) {
		SCOPED_TRACE(script);
		auto* const button = Make(5853, CppScripts::GetScript(nullptr, script));
		Use(*button, *player);
		for (auto& recorder : recorders) {
			ASSERT_EQ(recorder->heard.size(), 1u);
			EXPECT_EQ(recorder->heard[0].name, name);
			EXPECT_EQ(recorder->heard[0].sender, button->GetObjectID());
			recorder->heard.clear();
		}
	}
}

// A missing group ends the place piece there, as the error does in the original script
TEST_F(GpButtonScriptsTest, PlaceStopsAtAMissingGroup) {
	NotifyRecorder pad;
	NotifyRecorder climb;
	Make(5899, &pad)->AddToGroup("GP_Pad");
	Make(5901, &climb)->AddToGroup("GP_Climb");
	auto* const button = Make(5853, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_place_01.lua"));
	Use(*button, *MakePlayer(NiPoint3Constant::ZERO));
	EXPECT_EQ(pad.heard.size(), 1u);
	EXPECT_TRUE(climb.heard.empty());
}

// Reset tells the controls in GP_Control, by LOT
TEST_F(GpButtonScriptsTest, ResetTellsTheControls) {
	std::vector<std::pair<LOT, std::unique_ptr<NotifyRecorder>>> recorders;
	for (const LOT lot : { 5899, 5900, 5901, 5925, 5926, 5927, 5855, 5853 }) {
		auto& [_, recorder] = recorders.emplace_back(lot, std::make_unique<NotifyRecorder>());
		Make(lot, recorder.get())->AddToGroup("GP_Control");
	}
	NotifyRecorder outside;
	Make(5899, &outside);
	auto* const reset = Make(5951, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_reset.lua"));
	Use(*reset, *MakePlayer(NiPoint3Constant::ZERO));
	for (const auto& [lot, recorder] : recorders) {
		if (lot == 5853) {
			EXPECT_TRUE(recorder->heard.empty());
			continue;
		}
		ASSERT_EQ(recorder->heard.size(), 1u) << lot;
		EXPECT_EQ(recorder->heard[0].name, "reset");
	}
	EXPECT_TRUE(outside.heard.empty());
}

// The level piece joins Level; the cancel button's script is empty
TEST_F(GpButtonScriptsTest, LevelJoinsItsGroup) {
	auto* const level = Make(5850, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_level.lua"));
	level->GetScript()->OnStartup(level);
	EXPECT_EQ(Game::entityManager->GetEntitiesInGroup("Level"), std::vector<Entity*>{ level });
	EXPECT_TRUE(CppScripts::IsPorted("scripts\\ai\\WILD\\L_GP_cancel.lua"));
}

// Using a control or play lets the player start the speed its client script casts at it, and then the normal speed at a
// stop button or reset (cast on their use before the server hears of it)
TEST_F(GpButtonScriptsTest, UseAllowsTheSpeedTheClientScriptCasts) {
	std::set<LWOOBJID> normalButtons;
	for (const LOT lot : { 5879, 5936, 5951 }) normalButtons.insert(Make(lot, nullptr)->GetObjectID());
	auto* const cancel = Make(5856, nullptr);

	struct Case {
		const char* name;
		Entity* button;
		uint32_t skill;
	};
	auto* const playScript = CppScripts::GetClientScriptServerPart("scripts\\client\\ai\\WILD\\L_GP_play_client.lua");
	ASSERT_NE(playScript, nullptr);
	const Case cases[] = {
		{ "console", Make(5855, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_control-console.lua")), 66 },
		{ "pillar", Make(5899, CppScripts::GetScript(nullptr, "scripts\\ai\\WILD\\L_GP_control-platforms.lua")), 66 },
		{ "play", Make(5878, playScript), 170 },
		{ "play 02", Make(5933, playScript), 170 },
	};
	for (const auto& [name, button, skill] : cases) {
		SCOPED_TRACE(name);
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		auto* const skills = player->AddComponent<SkillComponent>(-1);
		if (button->GetScript()) button->GetScript()->OnStartup(button);
		EXPECT_FALSE(skills->IsScriptCastAllowed(skill, button->GetObjectID()));
		Use(*button, *player);
		EXPECT_TRUE(skills->IsScriptCastAllowed(skill, button->GetObjectID()));
		EXPECT_FALSE(skills->IsScriptCastAllowed(skill, cancel->GetObjectID()));
		for (const auto id : normalButtons) EXPECT_TRUE(skills->IsScriptCastAllowed(GpSpeed::NORMAL_SKILL, id));
		EXPECT_FALSE(skills->IsScriptCastAllowed(GpSpeed::NORMAL_SKILL, button->GetObjectID()));
	}
}

// A user without a skill component (not a player) gets nothing, and nothing breaks
TEST_F(GpButtonScriptsTest, UseByAnObjectWithoutSkills) {
	auto* const play = Make(5878, CppScripts::GetClientScriptServerPart("scripts\\client\\ai\\WILD\\L_GP_play_client.lua"));
	auto* const user = Make(1, nullptr);
	Use(*play, *user);
	EXPECT_EQ(user->GetComponent<SkillComponent>(), nullptr);
}

// Every use of a control or button ends there (TerminateInteraction from the interaction, the button ending it), so the
// same one can be used again: controls, place pieces, trash, reset, cancel, play and stop
TEST_F(GpButtonScriptsTest, EveryUseEnds) {
	const auto server = [](const char* script) { return CppScripts::GetScript(nullptr, script); };
	const auto client = [](const char* script) { return CppScripts::GetClientScriptServerPart(script); };
	const std::pair<LOT, CppScripts::Script*> buttons[] = {
		{ 5855, server("scripts\\ai\\WILD\\L_GP_control-console.lua") },
		{ 5899, server("scripts\\ai\\WILD\\L_GP_control-platforms.lua") },
		{ 5853, server("scripts\\ai\\WILD\\L_GP_place_01.lua") },
		{ 5940, server("scripts\\ai\\WILD\\L_GP_trash_01.lua") },
		{ 5951, server("scripts\\ai\\WILD\\L_GP_reset.lua") },
		{ 5856, server("scripts\\ai\\WILD\\L_GP_cancel.lua") },
		{ 5878, client("scripts\\client\\ai\\WILD\\L_GP_play_client.lua") },
		{ 5933, client("scripts\\client\\ai\\WILD\\L_GP_play_02_client.lua") },
		{ 5879, client("scripts\\client\\ai\\WILD\\L_GP_stop-play_client.lua") },
		{ 5936, client("scripts\\client\\ai\\WILD\\L_GP_stop-play_client_02.lua") },
	};
	for (const auto& [lot, script] : buttons) {
		SCOPED_TRACE(lot);
		ASSERT_NE(script, nullptr);
		ASSERT_NE(script, CppScripts::GetInvalidScript());
		auto* const button = Make(lot, script);
		script->OnStartup(button);
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		const auto sent = PacketTestUtils::Capture([&] { Use(*button, *player); });
		const auto ends = GameMessageTestUtils::SentGameMessages<GameMessages::TerminateInteraction>(sent);
		ASSERT_EQ(ends.size(), 1u);
		EXPECT_EQ(ends[0].target, player->GetObjectID());
		EXPECT_EQ(ends[0].type, eTerminateType::FROM_INTERACTION);
		EXPECT_EQ(ends[0].terminator, button->GetObjectID());
	}
}

namespace {
	// The play speed as the client casts it: a run speed of 200 under a duration of 10000 s
	class PlaySpeed final : public Behavior {
	public:
		explicit PlaySpeed(const uint32_t behaviorId) : Behavior(behaviorId) {}

		void Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) override {
			branch.duration = 10000.0f;
			auto* const caster = Game::entityManager->GetEntity(context->caster);
			caster->GetComponent<ControllablePhysicsComponent>()->AddSpeedboost(200.0f);
			context->RegisterTimerBehavior(this, branch);
		}

		void Timer(BehaviorContext* context, BehaviorBranchContext branch, LWOOBJID second) override {
			auto* const caster = Game::entityManager->GetEntity(context->caster);
			caster->GetComponent<ControllablePhysicsComponent>()->RemoveSpeedboost(200.0f);
		}
	};
}

// Stop, reset and a control's use end the speeds of earlier uses, on the server and in the player's client (which
// would otherwise keep play's slow: the normal speed's 500 counts for nothing there); cancel, play and place don't
TEST_F(GpButtonScriptsTest, StopResetAndControlsEndTheEarlierSpeeds) {
	constexpr uint32_t PLAY_SPEED = 990170;
	PlaySpeed playSpeed(PLAY_SPEED);
	const auto server = [](const char* script) { return CppScripts::GetScript(nullptr, script); };
	const auto client = [](const char* script) { return CppScripts::GetClientScriptServerPart(script); };
	struct Case {
		LOT lot;
		CppScripts::Script* script;
		bool ends;
	};
	const Case cases[] = {
		{ 5879, client("scripts\\client\\ai\\WILD\\L_GP_stop-play_client.lua"), true },
		{ 5936, client("scripts\\client\\ai\\WILD\\L_GP_stop-play_client_02.lua"), true },
		{ 5951, server("scripts\\ai\\WILD\\L_GP_reset.lua"), true },
		{ 5855, server("scripts\\ai\\WILD\\L_GP_control-console.lua"), true },
		{ 5899, server("scripts\\ai\\WILD\\L_GP_control-platforms.lua"), true },
		{ 5856, server("scripts\\ai\\WILD\\L_GP_cancel.lua"), false },
		{ 5878, client("scripts\\client\\ai\\WILD\\L_GP_play_client.lua"), false },
		{ 5853, server("scripts\\ai\\WILD\\L_GP_place_01.lua"), false },
	};
	for (const auto& [lot, script, ends] : cases) {
		SCOPED_TRACE(lot);
		ASSERT_NE(script, nullptr);
		auto* const button = Make(lot, script);
		script->OnStartup(button);
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		auto* const skills = player->AddComponent<SkillComponent>(-1);
		auto* const physics = player->GetComponent<ControllablePhysicsComponent>();
		RakNet::BitStream empty;
		ASSERT_TRUE(skills->CastPlayerSkill(PLAY_SPEED, 1, empty, player->GetObjectID()));
		ASSERT_FLOAT_EQ(physics->GetSpeedMultiplier(), 0.4f);

		const auto sent = PacketTestUtils::Capture([&] { Use(*button, *player); });
		const auto cancels = GameMessageTestUtils::SentGameMessages<GameMessages::CancelSkillCast>(sent);
		if (ends) {
			EXPECT_FLOAT_EQ(physics->GetSpeedMultiplier(), 1.0f);
			EXPECT_TRUE(physics->GetActiveSpeedboosts().empty());
			ASSERT_EQ(cancels.size(), 1u);
			EXPECT_EQ(cancels[0].target, player->GetObjectID());
		} else {
			EXPECT_FLOAT_EQ(physics->GetSpeedMultiplier(), 0.4f);
			EXPECT_TRUE(cancels.empty());
		}
		skills->Reset();
	}
	Behavior::Cache.erase(PLAY_SPEED);
}

// A player who falls in the water is held and drowns, and 2 s later is put back on the plane's bank and let go; other
// objects fall in for nothing. The death planes have only client scripts, so the server runs them as their server part.
// The fire and spike traps' client scripts do the same with burn and shocked; the server runs that in their server
// scripts, which still tell the traps control they loaded
TEST_F(GpButtonScriptsTest, DeathPlanesDrownAndPutBack) {
	struct Case {
		const char* script;
		bool clientScript;
		LOT lot;
		const char* timer;
		NiPoint3 bank;
		const char16_t* animation;
	};
	const Case cases[] = {
		{ "scripts\\client\\ai\\WILD\\L_GP_death-left_client.lua", true, 5921, "LeftDeathTeleport", { -173.5f, 190.0f, -561.74f }, u"drown" },
		{ "scripts\\client\\ai\\WILD\\L_GP_death-right_client.lua", true, 5922, "RightDeathTeleport", { -106.02f, 189.99f, -561.75f }, u"drown" },
		{ "scripts\\ai\\WILD\\L_GP_fire-trap.lua", false, 5917, "FireDeathTeleport", { -106.02f, 189.99f, -561.75f }, u"burn" },
		{ "scripts\\ai\\WILD\\L_GP_spike-trap.lua", false, 5918, "SpikeDeathTeleport", { -106.02f, 189.99f, -561.75f }, u"shocked" },
	};
	for (const auto& [scriptName, clientScript, lot, timer, bank, animation] : cases) {
		SCOPED_TRACE(scriptName);
		auto* const script = clientScript ? CppScripts::GetClientScriptServerPart(scriptName) : CppScripts::GetScript(nullptr, scriptName);
		ASSERT_NE(script, nullptr);
		ASSERT_NE(script, CppScripts::GetInvalidScript());
		auto* const plane = Make(lot, script, { -142.04f, 184.23f, -564.19f });
		auto* const player = MakePlayer(NiPoint3Constant::ZERO);
		player->AddComponent<RenderComponent>(-1);
		player->SetPosition({ -150.0f, 184.0f, -561.74f });

		auto* const crate = Make(5884, nullptr);
		GameMessages::CollisionPhantom crateIn;
		crateIn.other = crate;
		const auto crateSent = PacketTestUtils::Capture([&] { ScriptComponent::Forward(*plane, crateIn); });
		EXPECT_TRUE(GameMessageTestUtils::SentGameMessages<GameMessages::SetUserCtrlCompPause>(crateSent).empty());
		EXPECT_EQ(plane->GetVar<LWOOBJID>(GpDeathPlane::DROWNING), LWOOBJID_EMPTY);

		GameMessages::CollisionPhantom in;
		in.other = player;
		const auto inSent = PacketTestUtils::Capture([&] { ScriptComponent::Forward(*plane, in); });
		const auto pauses = GameMessageTestUtils::SentGameMessages<GameMessages::SetUserCtrlCompPause>(inSent);
		ASSERT_EQ(pauses.size(), 1u);
		EXPECT_EQ(pauses[0].target, player->GetObjectID());
		EXPECT_TRUE(pauses[0].bPaused);
		const auto animations = GameMessageTestUtils::SentGameMessages<GameMessages::PlayAnimation>(inSent);
		ASSERT_EQ(animations.size(), 1u);
		EXPECT_EQ(animations[0].target, player->GetObjectID());
		EXPECT_EQ(animations[0].animationID, animation);
		EXPECT_EQ(plane->GetVar<LWOOBJID>(GpDeathPlane::DROWNING), player->GetObjectID());

		// Another timer does nothing
		FireTimer(*plane, "Other");
		EXPECT_EQ(player->GetPosition(), NiPoint3(-150.0f, 184.0f, -561.74f));

		const auto backSent = PacketTestUtils::Capture([&] { FireTimer(*plane, timer); });
		EXPECT_EQ(player->GetPosition(), bank);
		const auto teleports = GameMessageTestUtils::SentGameMessages<GameMessages::Teleport>(backSent);
		ASSERT_EQ(teleports.size(), 1u);
		EXPECT_EQ(teleports[0].target, player->GetObjectID());
		EXPECT_EQ(teleports[0].pos, bank);
		const auto unpauses = GameMessageTestUtils::SentGameMessages<GameMessages::SetUserCtrlCompPause>(backSent);
		ASSERT_EQ(unpauses.size(), 1u);
		EXPECT_FALSE(unpauses[0].bPaused);
	}
}
