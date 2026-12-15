#pragma once

#include "dCommonVars.h"
#include "Entity.h"
#include "GUID.h"
#include "Component.h"
#include "eReplicaComponentType.h"

struct ObjectLoadState;

namespace GameMessages {
	struct ActivateNDAudioMusicCue;
	struct DeactivateNDAudioMusicCue;
}

struct MusicCue {
	std::string name;
	uint32_t result;
	float boredomTime;

	MusicCue(std::string name, float boredomTime = -1.0, uint32_t result = 1){
		this->name = name;
		this->result = result;
		this->boredomTime = boredomTime;
	};

	void Serialize(RakNet::BitStream& outBitStream);
};

struct MusicParameter {
	std::string name;
	float value;

	MusicParameter(std::string name, float value = 0.0){
		this->name = name;
		this->value = value;
	}

	void Serialize(RakNet::BitStream& outBitStream);
};

struct GUIDResults{
	GUID guid;
	uint32_t result;

	GUIDResults(std::string guidString, uint32_t result = 1){
		this->guid = GUID(guidString);
		this->result = result;
	}

	void Serialize(RakNet::BitStream& outBitStream);
};

struct MixerProgram {
	std::string name;
	uint32_t result;

	// Live wrote result 1 for every mixer program, as for the cues and ambient sounds
	MixerProgram(std::string name, uint32_t result = 1){
		this->name = name;
		this->result = result;
	}

	void Serialize(RakNet::BitStream& outBitStream);
};


class SoundTriggerComponent : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SOUND_TRIGGER;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);
	explicit SoundTriggerComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;
	// A cue keeps a count of its activations (serialized after its name): turning it on again counts up and takes
	// the new boredom time, turning it off counts down (forced: to 0), and it goes at 0. Every change is serialized.
	void ActivateMusicCue(const std::string& name, float bordemTime = -1.0);
	void DeactivateMusicCue(const std::string& name, bool forced = false);

	// Scripts' music cue messages to the trigger
	bool MsgActivateNDAudioMusicCue(GameMessages::ActivateNDAudioMusicCue& msg);
	bool MsgDeactivateNDAudioMusicCue(GameMessages::DeactivateNDAudioMusicCue& msg);

	const std::vector<MusicCue>& GetMusicCues() const { return m_MusicCues; }

private:

	std::vector<MusicCue> m_MusicCues;
	std::vector<MusicParameter> m_MusicParameters;
	std::vector<GUIDResults> m_2DAmbientSounds;
	std::vector<GUIDResults> m_3DAmbientSounds;
	std::vector<MixerProgram> m_MixerPrograms;

	bool m_Dirty = false;
};
