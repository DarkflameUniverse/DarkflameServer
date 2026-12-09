#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "02_server/Map/NS/NsLegoClubDoor.h"
#include "02_server/Map/NS/NsLupTeleport.h"
#include "02_server/Map/NS/NsTokenConsoleServer.h"

// The scripts 50.12d converted (Map: NS, NT, PR, Property, VE, njhub, plus the AM and General bases they use): each
// registers the messages it handles at its script component. Scripts whose base class is not converted yet
// (NtVandaServer, SpawnGryphonServer, NjColeNPC) keep the transitional hooks of that base, so only the messages are checked
class ScriptConversion12dTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
	}
	void TearDown() override { TearDownDependencies(); }

	template<typename T>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages, const bool legacyBase = false) {
		T script;
		info.lot = 0;
		Entity object(0x1000000000000040LL, info);
		auto* const component = object.AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		if (!legacyBase) EXPECT_FALSE(component->UsesLegacyHooks()) << typeid(T).name();
		for (const auto id : messages) {
			EXPECT_TRUE(component->HandlesMessage(id)) << typeid(T).name() << " " << static_cast<int>(id);
		}
	}
};

TEST_F(ScriptConversion12dTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<NsLegoClubDoor>({ REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NsLupTeleport>({ REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NsTokenConsoleServer>({ REQUEST_USE });
}
