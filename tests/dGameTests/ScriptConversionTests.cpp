#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "eQuickBuildState.h"

#include "02_server/Map/AM/AmScrollReaderServer.h"
#include "02_server/Map/FV/FvFong.h"
#include "02_server/Map/General/GrowingFlower.h"
#include "02_server/Map/General/Ninjago/FireTempleBossActivatorsServer.h"
#include "02_server/Map/NT/NtConsoleTeleportServer.h"
#include "02_server/Map/njhub/FireTransRocksManager.h"
#include "EquipmentScripts/Turret.h"
#include "ai/AG/AgSalutingNpcs.h"
#include "ai/GF/GfBananaCluster.h"
#include "ai/GF/TriggerAmbush.h"
#include "ai/MINIGAME/SG_GF/ZoneSGServer.h"
#include "ai/NS/ClRing.h"
#include "ai/NS/NsGetFactionMissionServer.h"
#include "ai/NS/WH/RockHydrantSmashable.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The scripts 50.12b converted to registered messages: each registers its messages at the script component and hears
// them through the same paths as before (behaviour unchanged)
class ScriptConversionTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OBJECT = 0x1000000000000040LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> object;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		Game::entityManager->_addEntity(player.get());
	}

	void TearDown() override {
		if (object) Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		object.reset();
		character.reset();
		TearDownDependencies();
	}

	// The object with the script, its messages registered as at Startup
	ScriptComponent* Make(CppScripts::Script& script) {
		info.lot = 0;
		object = std::make_unique<Entity>(OBJECT, info);
		info.settings.values.clear();
		Game::entityManager->_addEntity(object.get());
		auto* const component = object->AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		return component;
	}

	void Timer(const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		object->HandleMsg(timer);
	}
};

TEST_F(ScriptConversionTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	FvFong fong;
	EXPECT_TRUE(Make(fong)->HandlesMessage(MISSION_DIALOGUE_OK));
	EXPECT_FALSE(object->GetComponent<ScriptComponent>()->UsesLegacyHooks());
	NsGetFactionMissionServer faction;
	EXPECT_TRUE(Make(faction)->HandlesMessage(RESPOND_TO_MISSION));
	AmScrollReaderServer scroll;
	EXPECT_TRUE(Make(scroll)->HandlesMessage(MESSAGE_BOX_RESPOND));
	NtConsoleTeleportServer console;
	auto* const consoleComponent = Make(console);
	for (const auto id : { REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE }) {
		EXPECT_TRUE(consoleComponent->HandlesMessage(id)) << static_cast<int>(id);
	}
	GfBananaCluster banana;
	EXPECT_TRUE(Make(banana)->HandlesMessage(ON_HIT));
	EXPECT_TRUE(object->GetComponent<ScriptComponent>()->HandlesMessage(TIMER_DONE));
	AgSalutingNpcs saluting;
	EXPECT_TRUE(Make(saluting)->HandlesMessage(EMOTE_RECEIVED));
	ClRing ring;
	EXPECT_TRUE(Make(ring)->HandlesMessage(COLLISION_PHANTOM));
	RockHydrantSmashable hydrant;
	EXPECT_TRUE(Make(hydrant)->HandlesMessage(DIE));
}

// L_GF_TRIGGER_AMBUSH: only a player sets it off; its timer resets it
TEST_F(ScriptConversionTests, TriggerAmbushProximityAndTimer) {
	TriggerAmbush script;
	Make(script);
	Entity other(OBJECT + 1, info);
	GameMessages::ProximityUpdate update;
	update.other = &other;
	update.name = "ambush";
	update.status = "ENTER";
	object->HandleMsg(update);
	EXPECT_FALSE(object->GetVar<bool>(u"triggered"));

	object->SetVar(u"triggered", true);
	Timer("TriggeredTimer");
	EXPECT_FALSE(object->GetVar<bool>(u"triggered"));
}

// TURRET: building while a builder is on it, back to its tick once built
TEST_F(ScriptConversionTests, TurretQuickBuildMessages) {
	Turret script;
	Make(script);
	GameMessages::RebuildStart start;
	start.user = player.get();
	object->HandleMsg(start);
	EXPECT_TRUE(object->GetVar<bool>(u"building"));

	GameMessages::RebuildNotifyStateEvent state;
	state.msg.state = eQuickBuildState::COMPLETED;
	object->HandleMsg(state);
	EXPECT_FALSE(object->GetVar<bool>(u"building"));

	object->SetVar<int32_t>(u"currentTime", 3);
	Timer("TickTime");
	EXPECT_EQ(object->GetVar<int32_t>(u"currentTime"), 4);
}

// GrowingFlower: a water spray skill event makes it bloom, once
TEST_F(ScriptConversionTests, GrowingFlowerSkillEvent) {
	GrowingFlower script;
	Make(script);
	GameMessages::SkillEventFired fired;
	fired.caster = object.get();
	fired.message = "other";
	object->HandleMsg(fired);
	EXPECT_FALSE(object->GetVar<bool>(u"blooming"));
	fired.message = "waterspray";
	object->HandleMsg(fired);
	EXPECT_TRUE(object->GetVar<bool>(u"blooming"));
	EXPECT_TRUE(object->GetNetworkVar<bool>(u"blooming"));
}

// L_FIRE_TRANS_ROCKS_MANAGER: a rock tells it it is down (a NotifyObject only its script hears)
TEST_F(ScriptConversionTests, FireTransRocksManagerHearsRockDown) {
	FireTransRocksManager script;
	Make(script);
	object->SetVar<int32_t>(u"NumberOfRocks", 2);
	Entity rock(OBJECT + 2, info);
	GameMessages::NotifyObjectEvent notify;
	notify.msg.name = u"PlatformDown";
	notify.sender = &rock;
	object->HandleMsg(notify);
	EXPECT_EQ(object->GetVar<std::vector<LWOOBJID>>(u"PlatTable"), std::vector<LWOOBJID>{ OBJECT + 2 });
	// Not twice for the same rock
	object->HandleMsg(notify);
	EXPECT_EQ(object->GetVar<std::vector<LWOOBJID>>(u"PlatTable").size(), 1u);
}

// L_GF_SG (ShootingGalleryZone): the zone control keeps the player that loaded
TEST_F(ScriptConversionTests, ShootingGalleryZoneKeepsLoadedPlayer) {
	ZoneSGServer script;
	auto* const component = Make(script);
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::OBJECT_LOADED));
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::ACTIVITY_STATE_CHANGE_REQUEST));
	GameMessages::PlayerLoadedEvent loaded;
	loaded.msg.playerID = PLAYER;
	loaded.sender = player.get();
	ScriptComponent::Forward(*object, loaded);
	EXPECT_EQ(script.GetState(object.get()).activityPlayer, PLAYER);
}

// L_FIRETEMPLE_BOSS_ACTIVATORS_SERVER: converted on a converted rail activator script, so it registers the rail
// post's and the activator's messages as well as its own use
TEST_F(ScriptConversionTests, FireTempleBossActivatorOnConvertedParents) {
	FireTempleBossActivatorsServer script;
	auto* const component = Make(script);
	EXPECT_FALSE(component->UsesLegacyHooks());
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::REQUEST_USE));
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::NOTIFY_OBJECT));
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::REBUILD_NOTIFY_STATE));
}
