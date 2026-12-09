#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ScriptedActivityComponent.h"
#include "ShootingGalleryComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Records the answers and cinematic updates it is told of, and in what order the probes were told
	class BoxProbe final : public CppScripts::Script {
	public:
		explicit BoxProbe(std::vector<std::string>* const order = nullptr, const char* const name = "") : order(order), name(name) {}
		std::vector<std::string>* order;
		const char* name;
		int boxes = 0;
		int choices = 0;
		int cinematics = 0;
		LWOOBJID lastUser = LWOOBJID_EMPTY;
		std::u16string lastIdentifier;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&BoxProbe::OnMessageBoxResponse>();
			registrar.Register<&BoxProbe::OnChoiceBoxResponse>();
			registrar.Register<&BoxProbe::OnCinematicUpdate>();
		}
		void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
			++boxes;
			lastUser = event.sender->GetObjectID();
			lastIdentifier = event.msg.identifier;
			if (order) order->push_back(name);
		}
		void OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event) {
			++choices;
			lastUser = event.sender->GetObjectID();
			lastIdentifier = event.msg.buttonIdentifier;
		}
		void OnCinematicUpdate(Entity* self, GameMessages::CinematicUpdateEvent& event) {
			++cinematics;
			lastUser = event.sender->GetObjectID();
			lastIdentifier = event.msg.pathName;
		}
	};
}

// The answers to a message box or a choice box and the cinematic updates a client sends. An answer is for the player at
// the sender's address, to that player or to an object: the script of the object hears of it, but not an answer
// addressed to another player. A cinematic update is the player's own.
class BoxReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OBJECT = 0x1000000000000030LL;

	std::unique_ptr<Entity> entity;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> object;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	std::vector<std::string> order;
	BoxProbe script{ &order, "object" };
	BoxProbe otherScript;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		info.lot = 1;
		entity = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		entity->SetCharacter(character.get());
		entity->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), ClientAddress());
		other->AddComponent<ScriptComponent>(-1)->SetScript(&otherScript);
		info.lot = 0;
		object = std::make_unique<Entity>(OBJECT, info);
		object->AddComponent<ScriptComponent>(-1)->SetScript(&script);
		Game::entityManager->_addEntity(entity.get());
		Game::entityManager->_addEntity(other.get());
		Game::entityManager->_addEntity(object.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(PLAYER + 1);
		Game::entityManager->_removeEntity(PLAYER);
		entity->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		entity.reset();
		other.reset();
		object.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	template<typename Msg>
	bool Deliver(Entity& to, Msg msg, Entity* const sender) {
		msg.target = to.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return to.HandleMsg(event);
	}
};

TEST_F(BoxReceivedTests, MessageBoxAnswerReachesTheScriptOfItsObject) {
	GameMessages::MessageBoxRespond msg;
	msg.iButton = 1;
	msg.identifier = u"confirm";

	// An address with no player answers nothing
	EXPECT_FALSE(Deliver(*object, msg, nullptr));
	EXPECT_EQ(script.boxes, 0);
	EXPECT_TRUE(Deliver(*object, msg, entity.get()));
	EXPECT_EQ(script.boxes, 1);
	EXPECT_EQ(script.lastUser, PLAYER);
	EXPECT_EQ(script.lastIdentifier, u"confirm");

	// A box of the player's own
	EXPECT_FALSE(Deliver(*other, msg, entity.get()));
	EXPECT_EQ(otherScript.boxes, 0);
	EXPECT_TRUE(Deliver(*other, msg, other.get()));
	EXPECT_EQ(otherScript.boxes, 1);

	// A server-internal answer has no one answering
	GameMessages::Received<GameMessages::MessageBoxRespond> received;
	received.target = OBJECT;
	received.Handle(*object, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_EQ(script.boxes, 1);
}

TEST_F(BoxReceivedTests, ChoiceBoxAnswerReachesTheScriptOfItsObject) {
	GameMessages::ChoiceBoxRespond msg;
	msg.buttonIdentifier = u"choice";

	EXPECT_FALSE(Deliver(*object, msg, nullptr));
	EXPECT_FALSE(Deliver(*other, msg, entity.get()));
	EXPECT_EQ(script.choices + otherScript.choices, 0);
	EXPECT_TRUE(Deliver(*object, msg, entity.get()));
	EXPECT_EQ(script.choices, 1);
	EXPECT_EQ(script.lastUser, PLAYER);
	EXPECT_EQ(script.lastIdentifier, u"choice");
	EXPECT_TRUE(Deliver(*other, msg, other.get()));
	EXPECT_EQ(otherScript.choices, 1);
}

TEST_F(BoxReceivedTests, ActivityLobbyAnswerIsForTheAnswerer) {
	auto activity = std::make_unique<Entity>(OBJECT + 1, info);
	activity->AddComponent<ScriptedActivityComponent>(-1);
	GameMessages::MessageBoxRespond msg;
	msg.identifier = u"nothing";
	EXPECT_FALSE(Deliver(*activity, msg, nullptr));
	EXPECT_TRUE(Deliver(*activity, msg, entity.get()));
}

// The shooting galleries' scripts hear of every answer after the script of the object it is for.
TEST_F(BoxReceivedTests, GalleriesHearAfterTheObjectsScript) {
	BoxProbe galleryScript{ &order, "gallery" };
	auto gallery = std::make_unique<Entity>(OBJECT + 2, info);
	gallery->AddComponent<ShootingGalleryComponent>(-1);
	gallery->AddComponent<ScriptComponent>(-1)->SetScript(&galleryScript);
	Game::entityManager->_addEntity(gallery.get());
	// Entity::Initialize registers this once the components exist; these entities are built by hand
	object->RegisterMsg(MessageType::Game::MESSAGE_BOX_RESPOND, [this](GameMessages::GameMsg& msg) {
		return object->MsgMessageBoxRespond(static_cast<GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>&>(msg));
		});

	GameMessages::MessageBoxRespond msg;
	EXPECT_FALSE(Deliver(*object, msg, nullptr));
	EXPECT_EQ(galleryScript.boxes, 0);
	EXPECT_TRUE(Deliver(*object, msg, entity.get()));
	EXPECT_EQ(order, (std::vector<std::string>{ "object", "gallery" }));
	EXPECT_EQ(galleryScript.lastUser, PLAYER);
	// Not for another player's box
	EXPECT_FALSE(Deliver(*other, msg, entity.get()));
	Game::entityManager->_removeEntity(OBJECT + 2);
}

TEST_F(BoxReceivedTests, CinematicUpdateIsOnlyHandledForTheSender) {
	GameMessages::CinematicUpdate msg;
	msg.pathName = u"intro";
	EXPECT_FALSE(Deliver(*entity, msg, other.get()));
	EXPECT_FALSE(Deliver(*entity, msg, nullptr));
	// Sent to an object it is not handled either
	EXPECT_FALSE(Deliver(*object, msg, entity.get()));
	EXPECT_EQ(script.cinematics, 0);

	EXPECT_TRUE(Deliver(*entity, msg, entity.get()));
	EXPECT_EQ(script.cinematics, 1);
	EXPECT_EQ(script.lastUser, PLAYER);
	EXPECT_EQ(script.lastIdentifier, u"intro");
}

// Every scripted object's script hears of the cinematic once, the sending player's own too, with that player
TEST_F(BoxReceivedTests, CinematicUpdateReachesEveryScriptOnce) {
	BoxProbe playerScript;
	entity->AddComponent<ScriptComponent>(-1)->SetScript(&playerScript);
	GameMessages::CinematicUpdate msg;
	msg.pathName = u"intro";
	EXPECT_TRUE(Deliver(*entity, msg, entity.get()));
	EXPECT_EQ(playerScript.cinematics, 1);
	EXPECT_EQ(playerScript.lastUser, PLAYER);
	EXPECT_EQ(script.cinematics, 1);
	EXPECT_EQ(otherScript.cinematics, 1);
	EXPECT_EQ(otherScript.lastUser, PLAYER);
}

// The galleries hear of an answer through their handlers: the script once, the gallery's activity not at all (it takes
// only a client's answer to itself)
TEST_F(BoxReceivedTests, GalleriesHearAnAnswerOnlyInTheirScript) {
	BoxProbe galleryScript;
	auto gallery = std::make_unique<Entity>(OBJECT + 3, info);
	gallery->AddComponent<ShootingGalleryComponent>(-1);
	gallery->AddComponent<ScriptComponent>(-1)->SetScript(&galleryScript);
	gallery->AddComponent<ScriptedActivityComponent>(-1);
	Game::entityManager->_addEntity(gallery.get());
	object->RegisterMsg(MessageType::Game::MESSAGE_BOX_RESPOND, [this](GameMessages::GameMsg& msg) {
		return object->MsgMessageBoxRespond(static_cast<GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>&>(msg));
		});

	GameMessages::MessageBoxRespond msg;
	msg.identifier = u"Shooting_Gallery_Retry";
	EXPECT_TRUE(Deliver(*object, msg, entity.get()));
	EXPECT_EQ(galleryScript.boxes, 1);
	EXPECT_EQ(galleryScript.lastUser, PLAYER);
	EXPECT_EQ(galleryScript.lastIdentifier, u"Shooting_Gallery_Retry");

	// A server send naming nobody is no answer
	GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond> internal(msg);
	EXPECT_FALSE(gallery->HandleMsg(internal));
	EXPECT_EQ(galleryScript.boxes, 1);
	Game::entityManager->_removeEntity(OBJECT + 3);
}
