#include <gtest/gtest.h>

#include "GameDependencies.h"
#include "Entity.h"
#include "EffectsMessages.h"
#include "CppScripts.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "02_server/Map/GF/MastTeleport.h"

// Names the server reads from the shipped game data, spelt as the game spells them.

using namespace GameMessageTestUtils;

class GameSpellingsTest : public GameDependenciesTest {
protected:
	std::vector<std::unique_ptr<Entity>> entities;

	void SetUp() override { SetUpDependencies(); }

	void TearDown() override {
		for (const auto& entity : entities) Game::entityManager->_removeEntity(entity->GetObjectID());
		entities.clear();
		TearDownDependencies();
	}

	Entity* Add(const LWOOBJID id, const LOT lot) {
		info.lot = lot;
		auto* const entity = entities.emplace_back(std::make_unique<Entity>(id, info)).get();
		Game::entityManager->_addEntity(entity);
		return entity;
	}
};

// The Gnarled Forest masts' config: Cinematic=0:MastSwing_01 and LeadIn=1:1 (an integer)
TEST_F(GameSpellingsTest, TheMastSwingCinematicTakesTheMastsLeadIn) {
	auto* const mast = Add(0x1000, 6714);
	auto* const player = Add(0x1001, 1);
	mast->SetVar<std::u16string>(u"Cinematic", u"MastSwing_01");
	mast->SetVar<int32_t>(u"LeadIn", 1);
	mast->SetVar<LWOOBJID>(u"userID", player->GetObjectID());

	MastTeleport script;
	mast->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	const auto packets = Capture([&] {
		GameMessages::TimerDone timer;
		timer.name = "Start";
		mast->HandleMsg(timer);
	});
	const auto sent = SentGameMessages<GameMessages::PlayCinematic>(packets);
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].pathName, u"MastSwing_01");
	EXPECT_FLOAT_EQ(sent[0].leadIn, 1.0f);
}

// The summoned pets' and allies' script components (scripts\EquipmentScripts\StunImmunity.lua)
TEST_F(GameSpellingsTest, TheStunImmunityScriptLoadsByTheGamesPath) {
	auto* const pet = Add(0x1000, 8563);
	EXPECT_NE(CppScripts::GetScript(pet, "scripts\\EquipmentScripts\\StunImmunity.lua"), CppScripts::GetInvalidScript());
}
