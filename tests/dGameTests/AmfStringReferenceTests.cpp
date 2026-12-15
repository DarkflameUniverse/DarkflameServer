// AMF3 strings written once per value and then by reference (issue 1517), as live wrote them
#include <gtest/gtest.h>

#include "GameDependencies.h"
#include "Amf3.h"
#include "AmfSerialize.h"
#include "AMFDeserialize.h"
#include "BitStream.h"
#include "Entity.h"
#include "ChooseYourDestinationNsToNt.h"

namespace {
	std::string Hex(RakNet::BitStream& stream) {
		static const char* digits = "0123456789abcdef";
		std::string hex;
		for (uint32_t i = 0; i < stream.GetNumberOfBytesUsed(); i++) {
			hex += digits[stream.GetData()[i] >> 4];
			hex += digits[stream.GetData()[i] & 0xF];
		}
		return hex;
	}
}

class AmfStringReferenceTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// The NS/NT destination choice box (QueueChoiceBox in UIMessageServerToSingleClient) as a live server sent it: the
// second option's keys are references to the first option's (06 caption, 0a identifier, 0e image, 12 tooltipText)
TEST_F(AmfStringReferenceTest, ChoiceBoxMatchesLive) {
	Entity door(288300744895889448, info);
	AMFArrayValue args;
	ChooseYourDestinationNsToNt::FillChoiceBoxArgs(door, args);
	RakNet::BitStream stream;
	stream.Write<AMFBaseValue&>(args);
	EXPECT_EQ(Hex(stream),
		"09011d63616c6c6261636b436c69656e7406253238383330303734343839353838393434380f6f7074696f6e7309050109010f63617074"
		"696f6e061f255b55495f43484f4943455f4e535d156964656e74696669657206177a6f6e6549445f313230300b696d616765065b746578"
		"74757265732f75692f7a6f6e655f7468756d6e61696c732f4e696d6275735f53746174696f6e2e64647317746f6f6c74697054657874"
		"062b255b55495f43484f4943455f4e535f484f5645525d01090106061f255b55495f43484f4943455f4e545d0a06177a6f6e6549445f"
		"313930300e065574657874757265732f75692f7a6f6e655f7468756d6e61696c732f4e657875735f546f7765722e64647312062b255b"
		"55495f43484f4943455f4e545f484f5645525d011b7374724964656e746966696572061563686f696365446f6f720b7469746c650631"
		"255b55495f43484f4943455f44455354494e4154494f4e5d01");
}

// Keys and string values share the table; the empty string is never a reference; each written value starts a new table
TEST_F(AmfStringReferenceTest, ReferencesRoundTrip) {
	AMFArrayValue args;
	args.Insert("a", "a");
	args.Insert("b", "");
	args.Insert("c", "a");
	auto& dense = *args.PushArray();
	dense.Insert("b", "c");
	RakNet::BitStream stream;
	stream.Write<AMFBaseValue&>(args);
	// 09 03 | 03 'a' 06 00 (value "a" by reference) | 03 'b' 06 01 (empty, inline) | 03 'c' 06 00 | 01 |
	// 09 01 02 06 04 01 (dense array: key "b" and value "c" by reference)
	EXPECT_EQ(Hex(stream), "0903036106000362060103630600010901020604" "01");

	AMFDeserialize reader;
	const auto read = reader.Read(stream);
	ASSERT_NE(read, nullptr);
	auto* const array = static_cast<AMFArrayValue*>(read.get());
	EXPECT_EQ(array->Get<std::string>("a")->GetValue(), "a");
	EXPECT_EQ(array->Get<std::string>("b")->GetValue(), "");
	EXPECT_EQ(array->Get<std::string>("c")->GetValue(), "a");
	EXPECT_EQ(array->GetArray(0)->Get<std::string>("b")->GetValue(), "c");

	RakNet::BitStream again;
	again.Write<AMFBaseValue&>(args);
	EXPECT_EQ(Hex(again), Hex(stream));
}
