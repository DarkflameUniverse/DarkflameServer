// The pet notices: live's ClientNotifyPet from the pet that is out when its owner dies (1) and comes back (11), and
// the client's NotifyPet when its player bounces with the pet out (3), which moves the pet and sends nothing.
#include "GameDependencies.h"

#include "CombatMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PetComponent.h"
#include "PetControlComponent.h"
#include "PetMessages.h"
#include "SimplePhysicsComponent.h"
#include "BouncerComponent.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "ePetNotificationType.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

class PetNotifyTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID OWNER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER = 0x1000000000000002LL;
	static constexpr LWOOBJID PET = 0x0000400000000050LL;
	static constexpr LWOOBJID BOUNCER = 0x0000400000000051LL;

	std::unique_ptr<Entity> owner;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> pet;
	std::unique_ptr<Entity> bouncer;
	PetComponent* petComponent{};
	PetControlComponent* control{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		owner = std::make_unique<Entity>(OWNER, info);
		other = std::make_unique<Entity>(OTHER, info);
		pet = std::make_unique<Entity>(PET, info);
		bouncer = std::make_unique<Entity>(BOUNCER, info);
		control = owner->AddComponent<PetControlComponent>(-1);
		pet->AddComponent<SimplePhysicsComponent>(-1);
		petComponent = pet->AddComponent<PetComponent>(-1);
		for (auto* const entity : { owner.get(), other.get(), pet.get(), bouncer.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { OWNER, OTHER, PET, BOUNCER }) Game::entityManager->_removeEntity(id);
		bouncer.reset();
		pet.reset();
		other.reset();
		owner.reset();
		TearDownDependencies();
	}

	void PetOut() {
		petComponent->m_Owner = OWNER;
		control->SetActivePet(PET);
	}

	void BouncerTo(const NiPoint3& destination) {
		bouncer->SetVar<std::string>(u"bouncer_destination", std::to_string(destination.x) + "\x1f" +
			std::to_string(destination.y) + "\x1f" + std::to_string(destination.z));
		bouncer->AddComponent<BouncerComponent>(-1)->LoadConfigData();
	}

	bool Bounce(Entity& sender, const int32_t type = static_cast<int32_t>(ePetNotificationType::OWNER_USED_BOUNCER)) {
		GameMessages::NetGameMsgEvent<GameMessages::NotifyPet> event;
		event.target = PET;
		event.msg.target = PET;
		event.msg.ObjIDSource = sender.GetObjectID();
		event.msg.ObjToNotifyPetAbout = BOUNCER;
		event.msg.iPetNotificationType = type;
		event.sysAddr = ClientAddress();
		event.sender = &sender;
		return petComponent->MsgNotifyPet(event);
	}

	static GameMessages::ClientNotifyPet Notice(const ePetNotificationType type) {
		GameMessages::ClientNotifyPet notify;
		notify.target = PET;
		notify.ObjIDSource = OWNER;
		notify.iPetNotificationType = static_cast<int32_t>(type);
		return notify;
	}
};

// The owner's bounce: the pet goes to where the bouncer sends the player; no client is told anything
TEST_F(PetNotifyTests, TheOwnersBounceMovesThePet) {
	PetOut();
	const NiPoint3 destination(100.0f, 20.0f, -30.0f);
	BouncerTo(destination);
	const auto sent = Capture([&] { EXPECT_TRUE(Bounce(*owner)); });
	EXPECT_TRUE(sent.empty());
	EXPECT_EQ(pet->GetPosition(), destination);
}

// Another player's notice, or one to a wild pet, is not heard; other types from the owner do nothing
TEST_F(PetNotifyTests, OnlyTheOwnersBounceCounts) {
	BouncerTo(NiPoint3(100.0f, 20.0f, -30.0f));
	EXPECT_FALSE(Bounce(*owner)); // wild
	PetOut();
	EXPECT_FALSE(Bounce(*other));
	const auto sent = Capture([&] { EXPECT_TRUE(Bounce(*owner, 7)); });
	EXPECT_TRUE(sent.empty());
	EXPECT_EQ(pet->GetPosition(), NiPoint3Constant::ZERO);
}

// The owner dies: every client hides the pet (1); it comes back: every client shows it (11)
TEST_F(PetNotifyTests, TheOwnersDeathAndReturnAreNoticed) {
	PetOut();
	GameMessages::NetGameMsgEvent<GameMessages::Die> die;
	die.target = OWNER;
	die.msg.target = OWNER;
	const auto died = Capture([&] { owner->HandleMsg(die); });
	ASSERT_EQ(died.size(), 1u);
	EXPECT_PACKET_EQ(StructPacket(Notice(ePetNotificationType::OWNER_DIED)), FromCapture(died[0]));
	EXPECT_EQ(died[0].sysAddr, UNASSIGNED_SYSTEM_ADDRESS);

	const auto back = Capture([&] { control->OnOwnerResurrected(); });
	ASSERT_EQ(back.size(), 1u);
	EXPECT_PACKET_EQ(StructPacket(Notice(ePetNotificationType::OWNER_RESURRECTED)), FromCapture(back[0]));
}

// No pet out: nothing is sent
TEST_F(PetNotifyTests, NoPetNoNotice) {
	GameMessages::NetGameMsgEvent<GameMessages::Die> die;
	die.target = OWNER;
	die.msg.target = OWNER;
	EXPECT_TRUE(Capture([&] { owner->HandleMsg(die); }).empty());
}

// The notice's bytes (iPetNotificationType after the source)
TEST_F(PetNotifyTests, ClientNotifyPetRoundTrips) {
	const auto notice = Notice(ePetNotificationType::OWNER_RESURRECTED);
	RakNet::BitStream stream;
	notice.Serialize(stream);
	GameMessages::ClientNotifyPet read;
	ASSERT_TRUE(read.Deserialize(stream));
	EXPECT_EQ(read.ObjIDSource, OWNER);
	EXPECT_EQ(read.iPetNotificationType, 11);
}
