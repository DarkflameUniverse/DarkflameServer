// A script file is loaded once and shared by every object that runs it, as in the client each object runs its own
// copy of its script, so what one object's script remembers must not reach another object with the same script.
// Each test runs two objects on one script object and checks what one of them keeps from the other.
#include "GameDependencies.h"

#include "Amf3.h"
#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "RenderComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "ZoneMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "BaseConsoleTeleportServer.h"
#include "02_server/Map/NS/NsLegoClubDoor.h"
#include "02_server/Map/NS/NsLupTeleport.h"
#include "02_server/Map/NT/NtAssemblyTubeServer.h"
#include "02_server/Map/NT/NtBeamImaginationCollectors.h"
#include "02_server/Map/NT/NtImagBeamBuffer.h"
#include "02_server/Map/NT/NtParadoxTeleServer.h"
#include "ai/AG/AgJetEffectServer.h"
#include "ai/AG/AgShipPlayerShockServer.h"
#include "ai/FV/FvNinjaGuard.h"
#include "ai/GF/GfOrgan.h"

#include <gtest/gtest.h>

namespace {
	constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	constexpr LWOOBJID OTHER_PLAYER = 0x1000000000000002LL;

	std::vector<GameMessages::UIMessageServerToSingleClient> SentUIMessages(const std::vector<CapturedPacket>& packets) {
		std::vector<GameMessages::UIMessageServerToSingleClient> found;
		for (const auto& packet : packets) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != MessageType::Game::UI_MESSAGE_SERVER_TO_SINGLE_CLIENT) continue;
			auto& msg = found.emplace_back();
			EXPECT_TRUE(msg.Deserialize(bitStream));
			msg.target = target;
		}
		return found;
	}

	size_t CountSent(const std::vector<CapturedPacket>& packets, const MessageType::Game id) {
		const auto ids = GameMessageTestUtils::SentGameMessageIds(packets);
		return std::ranges::count(ids, id);
	}
}

class ScriptStatePerObjectTests : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> otherPlayer;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	std::vector<std::unique_ptr<Entity>> objects;
	LWOOBJID nextId = 0x0000400000000100LL;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());
		otherPlayer = std::make_unique<Entity>(OTHER_PLAYER, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		otherPlayer->SetCharacter(otherCharacter.get());
		otherPlayer->AddComponent<CharacterComponent>(-1, otherCharacter.get(), GameMessageTestUtils::ClientAddress());
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(otherPlayer.get());
		info.lot = 999;
	}

	void TearDown() override {
		for (const auto& object : objects) Game::entityManager->_removeEntity(object->GetObjectID());
		Game::entityManager->_removeEntity(PLAYER);
		Game::entityManager->_removeEntity(OTHER_PLAYER);
		objects.clear();
		player->SetCharacter(nullptr);
		otherPlayer->SetCharacter(nullptr);
		player.reset();
		otherPlayer.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	// An object in the world running script (the script's messages registered at its script component)
	Entity& MakeObject(CppScripts::Script* script, const LOT lot = 999) {
		info.lot = lot;
		auto& object = *objects.emplace_back(std::make_unique<Entity>(nextId++, info));
		info.lot = 999;
		object.Initialize();
		Game::entityManager->_addEntity(&object);
		if (script) object.AddComponent<ScriptComponent>(-1, "", false)->SetScript(script);
		return object;
	}

	dServerMock& Server() { return *static_cast<dServerMock*>(Game::server); }

	void Use(Entity& object, Entity& user) {
		GameMessages::RequestUse use;
		use.object = object.GetObjectID();
		GameMessages::RequestUseEvent event(use, user);
		ScriptComponent::Forward(object, event);
	}

	void Enter(Entity& object, Entity& other, const std::string& name) {
		GameMessages::ProximityUpdate update;
		update.other = &other;
		update.name = name;
		update.status = "ENTER";
		object.HandleMsg(update);
	}

	void Leave(Entity& object, Entity& other, const std::string& name) {
		GameMessages::ProximityUpdate update;
		update.other = &other;
		update.name = name;
		update.status = "LEAVE";
		object.HandleMsg(update);
	}

	void Timer(Entity& object, const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		object.HandleMsg(timer);
	}
};

// L_BASE_CONSOLE_TELEPORT_SERVER: a player who accepted one console's box is in that console's list of transferring
// players only
TEST_F(ScriptStatePerObjectTests, ConsoleTeleportPlayersArePerConsole) {
	BaseConsoleTeleportServer script;
	auto& first = MakeObject(nullptr);
	auto& second = MakeObject(nullptr);
	script.UpdatePlayerTable(&first, player.get(), true);
	EXPECT_TRUE(script.CheckPlayerTable(&first, player.get()));
	EXPECT_FALSE(script.CheckPlayerTable(&second, player.get()));
	EXPECT_EQ(first.GetVar<std::vector<LWOOBJID>>(u"transferingPlayers"), std::vector<LWOOBJID>{ PLAYER });
	// Adding twice keeps one entry; the other console's list is its own
	script.UpdatePlayerTable(&first, player.get(), true);
	script.UpdatePlayerTable(&second, otherPlayer.get(), true);
	EXPECT_EQ(first.GetVar<std::vector<LWOOBJID>>(u"transferingPlayers"), std::vector<LWOOBJID>{ PLAYER });
	EXPECT_EQ(second.GetVar<std::vector<LWOOBJID>>(u"transferingPlayers"), std::vector<LWOOBJID>{ OTHER_PLAYER });
	script.UpdatePlayerTable(&first, player.get(), false);
	EXPECT_FALSE(script.CheckPlayerTable(&first, player.get()));
	EXPECT_TRUE(script.CheckPlayerTable(&second, otherPlayer.get()));
}

// L_NS_LEGO_CLUB_DOOR / L_NS_LUP_TELEPORT: the choice box a door shows names that door as the box's callback and
// lists both destinations, every time
template<typename Door>
void ExpectDoorChoiceBoxes(Door& script, Entity& first, Entity& second, Entity& player, dServerMock& server, const int32_t choiceZone,
	const std::function<void(Entity&, Entity&)>& use) {
	script.OnStartup(&first);
	script.OnStartup(&second);
	// Both doors in the zone the choice is offered in; the player has been to Nexus Tower
	first.SetVar<int32_t>(u"currentZone", choiceZone);
	second.SetVar<int32_t>(u"currentZone", choiceZone);
	player.GetComponent<CharacterComponent>()->SetRespawnPoint(1900, NiPoint3Constant::ZERO);
	server.ClearSentPackets();
	use(first, player);
	use(first, player);
	use(second, player);
	const auto boxes = SentUIMessages(server.GetSentPackets());
	ASSERT_EQ(boxes.size(), 3u);
	for (size_t i = 0; i < boxes.size(); i++) {
		const auto& door = i < 2 ? first : second;
		EXPECT_EQ(boxes[i].strMessageName, "QueueChoiceBox");
		EXPECT_EQ(boxes[i].target, player.GetObjectID());
		const auto* const callback = boxes[i].args.Get<std::string>("callbackClient");
		ASSERT_NE(callback, nullptr);
		EXPECT_EQ(callback->GetValue(), std::to_string(door.GetObjectID()));
		const auto* const identifier = boxes[i].args.Get<std::string>("strIdentifier");
		ASSERT_NE(identifier, nullptr);
		EXPECT_EQ(identifier->GetValue(), "choiceDoor");
		const auto* const options = boxes[i].args.GetArray("options");
		ASSERT_NE(options, nullptr);
		ASSERT_NE(options->GetArray(0), nullptr);
		ASSERT_NE(options->GetArray(1), nullptr);
		EXPECT_EQ(options->GetArray(0)->Get<std::string>("identifier")->GetValue(), "zoneID_1200");
		EXPECT_EQ(options->GetArray(1)->Get<std::string>("identifier")->GetValue(), "zoneID_1900");
	}
}

TEST_F(ScriptStatePerObjectTests, ClubDoorChoiceBoxIsEachDoorsEveryTime) {
	NsLegoClubDoor script;
	auto& first = MakeObject(&script);
	auto& second = MakeObject(&script);
	ExpectDoorChoiceBoxes(script, first, second, *player, Server(), 1700, [this](Entity& door, Entity& user) { Use(door, user); });
}

TEST_F(ScriptStatePerObjectTests, LupTeleportChoiceBoxIsEachDoorsEveryTime) {
	NsLupTeleport script;
	auto& first = MakeObject(&script);
	auto& second = MakeObject(&script);
	ExpectDoorChoiceBoxes(script, first, second, *player, Server(), 1600, [this](Entity& door, Entity& user) { Use(door, user); });
}

// L_NT_ASSEMBLYTUBE_SERVER / L_NT_PARADOXTELE_SERVER: a player being teleported by a tube is not started again by
// that tube until the teleport ends
template<typename Tube>
void ExpectTubeTeleportsOncePerPlayer(Tube& script, Entity& tube, Entity& otherTube, Entity& player, Entity& otherPlayer, dServerMock& server,
	const std::function<void(Entity&, Entity&)>& enter, const float firstWait) {
	const auto stuns = [&server]() { return CountSent(server.GetSentPackets(), MessageType::Game::SET_STUNNED); };
	server.ClearSentPackets();
	enter(tube, player);
	EXPECT_EQ(stuns(), 1u);
	EXPECT_EQ(tube.GetVar<std::vector<LWOOBJID>>(u"teleportingPlayerTable"), std::vector<LWOOBJID>{ player.GetObjectID() });
	// Entering again while being teleported starts nothing
	enter(tube, player);
	EXPECT_EQ(stuns(), 1u);
	// Another tube and another player are not held up by it
	enter(otherTube, player);
	EXPECT_EQ(stuns(), 2u);
	enter(tube, otherPlayer);
	EXPECT_EQ(stuns(), 3u);
	EXPECT_EQ(otherTube.GetVar<std::vector<LWOOBJID>>(u"teleportingPlayerTable"), std::vector<LWOOBJID>{ player.GetObjectID() });
	// The teleport ends (the player is moved, then unlocked; both unlocks pop a stun): the tube takes them again.
	// (A callback timer starts on the tick after it is added.)
	tube.Update(0.0f);
	tube.Update(firstWait + 0.1f);
	tube.Update(0.0f);
	tube.Update(2.1f);
	EXPECT_EQ(tube.GetVar<std::vector<LWOOBJID>>(u"teleportingPlayerTable"), std::vector<LWOOBJID>{});
	enter(tube, player);
	EXPECT_EQ(stuns(), 6u);
	// A player who loads in while still listed (left the world during a teleport) is taken off the list
	GameMessages::PlayerLoadedEvent loaded;
	loaded.msg.playerID = player.GetObjectID();
	loaded.sender = &player;
	ScriptComponent::Forward(otherTube, loaded);
	EXPECT_EQ(otherTube.GetVar<std::vector<LWOOBJID>>(u"teleportingPlayerTable"), std::vector<LWOOBJID>{});
}

TEST_F(ScriptStatePerObjectTests, AssemblyTubeTeleportsAPlayerOnceAtATime) {
	NtAssemblyTubeServer script;
	auto& tube = MakeObject(&script);
	auto& otherTube = MakeObject(&script);
	ExpectTubeTeleportsOncePerPlayer(script, tube, otherTube, *player, *otherPlayer, Server(),
		[this](Entity& object, Entity& user) { Enter(object, user, "teleport"); }, 3.0f);
}

TEST_F(ScriptStatePerObjectTests, ParadoxTeleTeleportsAPlayerOnceAtATime) {
	NtParadoxTeleServer script;
	auto& tube = MakeObject(&script);
	auto& otherTube = MakeObject(&script);
	ExpectTubeTeleportsOncePerPlayer(script, tube, otherTube, *player, *otherPlayer, Server(),
		[this](Entity& object, Entity& user) { Enter(object, user, "teleport"); }, 2.0f);
}

// L_NT_IMAG_BEAM_BUFFER: each beam buffs the players in its own radius
TEST_F(ScriptStatePerObjectTests, ImagBeamBufferPlayersArePerBeam) {
	NtImagBeamBuffer script;
	auto& first = MakeObject(&script);
	auto& second = MakeObject(&script);
	Enter(first, *player, "ImagZone");
	Enter(first, *player, "ImagZone");
	Enter(second, *otherPlayer, "ImagZone");
	EXPECT_EQ(first.GetVar<std::vector<LWOOBJID>>(u"playersInZone"), std::vector<LWOOBJID>{ PLAYER });
	EXPECT_EQ(second.GetVar<std::vector<LWOOBJID>>(u"playersInZone"), std::vector<LWOOBJID>{ OTHER_PLAYER });
	// Leaving one beam (or a radius of another name) leaves the other as it was
	Leave(second, *player, "ImagZone");
	Leave(first, *player, "other");
	EXPECT_EQ(first.GetVar<std::vector<LWOOBJID>>(u"playersInZone"), std::vector<LWOOBJID>{ PLAYER });
	Leave(first, *player, "ImagZone");
	EXPECT_EQ(first.GetVar<std::vector<LWOOBJID>>(u"playersInZone"), std::vector<LWOOBJID>{});
	EXPECT_EQ(second.GetVar<std::vector<LWOOBJID>>(u"playersInZone"), std::vector<LWOOBJID>{ OTHER_PLAYER });
}

// L_NT_BEAM_IMAGINATION_COLLECTORS: each collector waits 5 to 15 s between beams, never twice the same wait in a row
TEST_F(ScriptStatePerObjectTests, BeamCollectorsKeepTheirOwnLastWait) {
	NtBeamImaginationCollectors script;
	auto& first = MakeObject(&script);
	auto& second = MakeObject(&script);
	script.OnStartup(&first);
	script.OnStartup(&second);
	const auto secondWait = second.GetVar<int32_t>(u"lastRandom");
	for (int i = 0; i < 20; i++) {
		const auto last = first.GetVar<int32_t>(u"lastRandom");
		EXPECT_GE(last, 5);
		EXPECT_LE(last, 15);
		Timer(first, "PlayFX");
		EXPECT_NE(first.GetVar<int32_t>(u"lastRandom"), last);
	}
	EXPECT_EQ(second.GetVar<int32_t>(u"lastRandom"), secondWait);
}

// L_AG_SHIP_PLAYER_SHOCK_SERVER: a console that is sparking ignores uses until its sparks stop; another console does not
TEST_F(ScriptStatePerObjectTests, ShipShockConsolesSparkOnTheirOwn) {
	AgShipPlayerShockServer script;
	auto& first = MakeObject(&script);
	auto& second = MakeObject(&script);
	Server().ClearSentPackets();
	Use(first, *player);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::KNOCKBACK), 1u);
	EXPECT_TRUE(first.GetVar<bool>(u"bActive"));
	// The sparking console ignores a use; the other one does not
	Use(first, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::KNOCKBACK), 1u);
	Use(second, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::KNOCKBACK), 2u);
	// Once its sparks stop, it shocks again
	Timer(first, "FXTime");
	EXPECT_FALSE(first.GetVar<bool>(u"bActive"));
	EXPECT_TRUE(second.GetVar<bool>(u"bActive"));
	Use(first, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::KNOCKBACK), 3u);
}

// L_AG_JET_EFFECT_SERVER: the mortar a radar fires credits that radar's builder (a server addition: the original
// script gives no credit); the console (6859) has no builder, and is in use until its cinematic is done
TEST_F(ScriptStatePerObjectTests, JetEffectBuilderIsTheRadarsOwn) {
	AgJetEffectServer script;
	auto& jetFx = MakeObject(nullptr);
	jetFx.AddToGroup("Jet_FX");
	auto& mortar = MakeObject(nullptr);
	mortar.AddToGroup("mortarMain");
	auto& radar = MakeObject(&script, 6209);
	auto& console = MakeObject(&script, 6859);
	script.OnQuickBuildComplete(&radar, player.get());
	Use(console, *otherPlayer);
	EXPECT_TRUE(console.GetVar<bool>(u"isInUse"));
	Timer(console, "PlayEffect");
	EXPECT_EQ(mortar.GetOwner(), &mortar);
	Timer(radar, "PlayEffect");
	EXPECT_EQ(mortar.GetOwner(), player.get());
	// The console in use takes no use until its cinematic is done
	Server().ClearSentPackets();
	Use(console, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::NOTIFY_CLIENT_OBJECT), 0u);
	Timer(console, "CineDone");
	EXPECT_FALSE(console.GetVar<bool>(u"isInUse"));
	Use(console, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::NOTIFY_CLIENT_OBJECT), 2u);
}

// L_FV_NINJA_GUARDS: a roar at one guard makes every guard of the other kind laugh (found through the guards' group)
TEST_F(ScriptStatePerObjectTests, NinjaGuardsLaughThroughTheirGroup) {
	FvNinjaGuard script;
	auto& left = MakeObject(&script, 7412);
	auto& right = MakeObject(&script, 11128);
	auto& otherRight = MakeObject(&script, 11128);
	for (auto* const guard : { &left, &right, &otherRight }) {
		guard->AddComponent<RenderComponent>(-1);
		script.OnStartup(guard);
		EXPECT_EQ(guard->GetGroups(), std::vector<std::string>{ "ninjaguard" });
	}
	const auto played = [this](const std::u16string& animation) {
		std::vector<LWOOBJID> targets;
		for (const auto& sent : GameMessageTestUtils::SentGameMessages<GameMessages::PlayAnimation>(Server().GetSentPackets())) {
			if (sent.animationID == animation) targets.push_back(sent.target);
		}
		std::ranges::sort(targets);
		return targets;
	};
	GameMessages::EmoteReceived emote;
	emote.senderID = PLAYER;
	emote.emoteID = 392;
	Server().ClearSentPackets();
	left.HandleMsg(emote);
	EXPECT_EQ(played(u"scared"), std::vector<LWOOBJID>{ left.GetObjectID() });
	EXPECT_EQ(played(u"laugh_rt"), (std::vector<LWOOBJID>{ right.GetObjectID(), otherRight.GetObjectID() }));
	Server().ClearSentPackets();
	right.HandleMsg(emote);
	EXPECT_EQ(played(u"laugh_lt"), std::vector<LWOOBJID>{ left.GetObjectID() });
	// Another emote: a shake of the head, nobody laughs
	Server().ClearSentPackets();
	emote.emoteID = 1;
	left.HandleMsg(emote);
	EXPECT_EQ(played(u"no"), std::vector<LWOOBJID>{ left.GetObjectID() });
	EXPECT_TRUE(played(u"laugh_rt").empty());
}

// L_GF_ORGAN: the organ is in use for 5 s after a tune, a network variable the client's organ script reads
TEST_F(ScriptStatePerObjectTests, OrganInUseIsANetworkVariable) {
	GfOrgan script;
	auto& organ = MakeObject(&script);
	auto& otherOrgan = MakeObject(&script);
	Server().ClearSentPackets();
	Use(organ, *player);
	EXPECT_TRUE(organ.GetNetworkVar<bool>(u"bIsInUse"));
	EXPECT_FALSE(otherOrgan.GetNetworkVar<bool>(u"bIsInUse"));
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::SCRIPT_NETWORK_VAR_UPDATE), 1u);
	// In use: a second tune is not played; the other organ plays
	Use(organ, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::PLAY_ND_AUDIO_EMITTER), 1u);
	Use(otherOrgan, *otherPlayer);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::PLAY_ND_AUDIO_EMITTER), 2u);
	Timer(organ, "reset");
	EXPECT_FALSE(organ.GetNetworkVar<bool>(u"bIsInUse"));
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::SCRIPT_NETWORK_VAR_UPDATE), 3u);
	Use(organ, *player);
	EXPECT_EQ(CountSent(Server().GetSentPackets(), MessageType::Game::PLAY_ND_AUDIO_EMITTER), 3u);
}
