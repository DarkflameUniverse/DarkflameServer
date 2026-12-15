// A sound trigger's music cues as scripts change them: each cue counts its activations. ActivateNDAudioMusicCue adds
// a cue or counts it up, DeactivateNDAudioMusicCue counts it down and it goes at 0; the new list is serialized
#include "GameDependencies.h"

#include "EffectsMessages.h"
#include "Entity.h"
#include "SoundTriggerComponent.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

class MusicCueTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	struct Cue { std::string name; uint32_t result; float boredomTime; };

	// The cue list of an update (not a construction), and that it was written at all
	static bool ReadCues(SoundTriggerComponent& trigger, std::vector<Cue>& cues) {
		RakNet::BitStream stream;
		trigger.Serialize(stream, false);
		bool dirty = false;
		EXPECT_TRUE(stream.Read(dirty));
		if (!dirty) return false;
		uint8_t count{};
		EXPECT_TRUE(stream.Read(count));
		cues.clear();
		for (uint8_t i = 0; i < count; i++) {
			uint8_t length{};
			EXPECT_TRUE(stream.Read(length));
			std::string name(length, '\0');
			EXPECT_TRUE(stream.Read(name.data(), length));
			Cue cue{ name, 0, 0.0f };
			EXPECT_TRUE(stream.Read(cue.result));
			EXPECT_TRUE(stream.Read(cue.boredomTime));
			cues.push_back(cue);
		}
		// The parameters, ambient sounds and mixer programs follow, empty here
		for (int i = 0; i < 4; i++) {
			uint8_t none{};
			EXPECT_TRUE(stream.Read(none));
			EXPECT_EQ(none, 0);
		}
		EXPECT_EQ(stream.GetNumberOfUnreadBits(), 0u);
		return true;
	}
};

TEST_F(MusicCueTests, ScriptsChangeTheCueListAndItIsSerialized) {
	info.lot = 5652;
	Entity trigger(0x1000000000009401LL, info);
	auto* const sound = trigger.AddComponent<SoundTriggerComponent>(-1);
	std::vector<Cue> cues;
	EXPECT_FALSE(ReadCues(*sound, cues));

	GameMessages::ActivateNDAudioMusicCue activate;
	activate.target = trigger.GetObjectID();
	activate.m_NDAudioMusicCueName = "NS_Concert_Song";
	EXPECT_TRUE(trigger.HandleMsg(activate));
	ASSERT_TRUE(ReadCues(*sound, cues));
	ASSERT_EQ(cues.size(), 1u);
	EXPECT_EQ(cues[0].name, "NS_Concert_Song");
	EXPECT_EQ(cues[0].result, 1u);
	EXPECT_FLOAT_EQ(cues[0].boredomTime, -1.0f);
	EXPECT_FALSE(ReadCues(*sound, cues)); // written once

	EXPECT_TRUE(trigger.HandleMsg(activate));
	ASSERT_TRUE(ReadCues(*sound, cues));
	ASSERT_EQ(cues.size(), 1u);
	EXPECT_EQ(cues[0].result, 2u);

	GameMessages::DeactivateNDAudioMusicCue deactivate;
	deactivate.target = trigger.GetObjectID();
	deactivate.m_NDAudioMusicCueName = "NS_Concert_Song";
	EXPECT_TRUE(trigger.HandleMsg(deactivate)); // counts down
	ASSERT_TRUE(ReadCues(*sound, cues));
	ASSERT_EQ(cues.size(), 1u);
	EXPECT_EQ(cues[0].result, 1u);
	EXPECT_TRUE(trigger.HandleMsg(deactivate)); // and goes at 0
	ASSERT_TRUE(ReadCues(*sound, cues));
	EXPECT_TRUE(cues.empty());

	// A cue that isn't there changes nothing
	EXPECT_TRUE(trigger.HandleMsg(deactivate));
	EXPECT_FALSE(ReadCues(*sound, cues));
}

// A forced deactivate drops the cue whatever its count; activating again takes the new boredom time
TEST_F(MusicCueTests, AForcedDeactivateDropsTheCue) {
	info.lot = 5652;
	Entity trigger(0x1000000000009402LL, info);
	auto* const sound = trigger.AddComponent<SoundTriggerComponent>(-1);
	sound->ActivateMusicCue("Cue", 5.0f);
	sound->ActivateMusicCue("Cue", 7.5f);
	sound->ActivateMusicCue("Cue", 7.5f);
	std::vector<Cue> cues;
	ASSERT_TRUE(ReadCues(*sound, cues));
	ASSERT_EQ(cues.size(), 1u);
	EXPECT_EQ(cues[0].result, 3u);
	EXPECT_FLOAT_EQ(cues[0].boredomTime, 7.5f);
	sound->DeactivateMusicCue("Cue", true);
	ASSERT_TRUE(ReadCues(*sound, cues));
	EXPECT_TRUE(cues.empty());
}
