// The replica blocks of the small components, byte for byte: the switch's one bit and the modular build's assembly
// block, which only a construction carries.
#include "GameDependencies.h"

#include "Entity.h"
#include "ModuleAssemblyComponent.h"
#include "PacketTestUtils.h"
#include "SwitchComponent.h"

#include <gtest/gtest.h>

using namespace PacketTestUtils;

class SmallReplicaBlockTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(SmallReplicaBlockTests, SwitchWritesItsStateOnEveryBlock) {
	Entity entity(95, info);
	auto* const component = entity.AddComponent<SwitchComponent>(-1);
	for (const bool construction : { true, false }) {
		for (const bool active : { false, true }) {
			component->SetActive(active);
			RakNet::BitStream actual;
			component->Serialize(actual, construction);
			RakNet::BitStream expected;
			expected.Write(active);
			EXPECT_PACKET_EQ(FromBitStream(expected), FromBitStream(actual));
		}
	}
}

TEST_F(SmallReplicaBlockTests, ModularBuildConstructionWritesTheAssembly) {
	Entity entity(96, info);
	auto* const component = entity.AddComponent<ModuleAssemblyComponent>(-1);
	component->SetSubKey(0x1000000000000001LL);
	component->SetUseOptionalParts(true);
	component->SetAssemblyPartsLOTs(u"1+2");

	RakNet::BitStream actual;
	component->Serialize(actual, true);
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write1(); // a subkey follows
	expected.Write<LWOOBJID>(0x1000000000000001LL);
	expected.Write1(); // use optional parts
	expected.Write<uint16_t>(4);
	for (const char16_t c : std::u16string(u"1;2;")) expected.Write(c); // '+' is written as ';', and one ends the list
	EXPECT_PACKET_EQ(FromBitStream(expected), FromBitStream(actual));
}

TEST_F(SmallReplicaBlockTests, ModularBuildWithoutASubkeyWritesNoneAndAnUpdateNothing) {
	Entity entity(97, info);
	auto* const component = entity.AddComponent<ModuleAssemblyComponent>(-1);
	RakNet::BitStream actual;
	component->Serialize(actual, true);
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write0();
	expected.Write0();
	expected.Write<uint16_t>(0);
	EXPECT_PACKET_EQ(FromBitStream(expected), FromBitStream(actual));

	RakNet::BitStream update;
	component->Serialize(update, false);
	EXPECT_EQ(update.GetNumberOfBitsUsed(), 0u);
}
