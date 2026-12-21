#include "SoundTriggerComponent.h"

#include <cstdio>

#include "Game.h"
#include "Logger.h"
#include "GameMessages.h"
#include "Amf3.h"

namespace {
	// Formats a GUID as {XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}, the way the client shows it.
	std::string GUIDToString(const GUID& guid) {
		const auto data4 = guid.GetData4();
		char buffer[0x27]{};
		std::snprintf(buffer, sizeof(buffer), "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
			static_cast<uint32_t>(guid.GetData1()), static_cast<uint32_t>(guid.GetData2()), static_cast<uint32_t>(guid.GetData3()),
			static_cast<uint32_t>(data4[0]), static_cast<uint32_t>(data4[1]), static_cast<uint32_t>(data4[2]), static_cast<uint32_t>(data4[3]),
			static_cast<uint32_t>(data4[4]), static_cast<uint32_t>(data4[5]), static_cast<uint32_t>(data4[6]), static_cast<uint32_t>(data4[7]));
		return buffer;
	}

	void PushAmbientSoundStates(AMFArrayValue& parent, const std::string_view name, const std::vector<GUIDResults>& sounds) {
		auto& states = parent.PushDebug(name);
		for (const auto& sound : sounds) {
			states.PushDebug(GUIDToString(sound.guid)).PushDebug<AMFIntValue>("Ref Count") = sound.result;
		}
	}
}

void MusicCue::Serialize(RakNet::BitStream& outBitStream){
	outBitStream.Write<uint8_t>(name.size());
	outBitStream.Write(name.c_str(), name.size());
	outBitStream.Write(result);
	outBitStream.Write(boredomTime);
}

void MusicParameter::Serialize(RakNet::BitStream& outBitStream){
	outBitStream.Write<uint8_t>(name.size());
	outBitStream.Write(name.c_str(), name.size());
	outBitStream.Write(value);
}

void GUIDResults::Serialize(RakNet::BitStream& outBitStream){
	guid.Serialize(outBitStream);
	outBitStream.Write(result);
}

void MixerProgram::Serialize(RakNet::BitStream& outBitStream){
	outBitStream.Write<uint8_t>(name.size());
	outBitStream.Write(name.c_str(), name.size());
	outBitStream.Write(result);
}
SoundTriggerComponent::SoundTriggerComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&SoundTriggerComponent::MsgGetObjectReportInfo);

	const auto musicCueName = parent->GetVar<std::string>(u"NDAudioMusicCue_Name");
	if (!musicCueName.empty()) {
		auto newCue = MusicCue(musicCueName);
		const auto musicCueBoredomTime = parent->GetVar<float>(u"NDAudioMusicCue_BoredomTime");
		if (musicCueBoredomTime) newCue.boredomTime = musicCueBoredomTime;
		this->m_MusicCues.push_back(newCue);
	}

	const auto musicParameterName = parent->GetVar<std::string>(u"NDAudioMusicParameter_Name");
	if (!musicParameterName.empty()) {
		auto newParams = MusicParameter(musicParameterName);
		const auto musicParameterValue = parent->GetVar<float>(u"NDAudioMusicParameter_Value");
		if (musicParameterValue) newParams.value = musicParameterValue;
		this->m_MusicParameters.push_back(newParams);
	}

	const auto guidString = parent->GetVar<std::string>(u"NDAudioEventGUID");
	if (!guidString.empty())
		this->m_2DAmbientSounds.push_back(GUIDResults(guidString));

	const auto guid2String = parent->GetVar<std::string>(u"NDAudioEventGUID2");
	if (!guid2String.empty())
		this->m_3DAmbientSounds.push_back(GUIDResults(guid2String));

	const auto mixerName = parent->GetVar<std::string>(u"NDAudioMixerProgram_Name");
	if (!mixerName.empty()) this->m_MixerPrograms.push_back(MixerProgram(mixerName));
}

void SoundTriggerComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(this->m_Dirty || bIsInitialUpdate);
	if (this->m_Dirty || bIsInitialUpdate) {
		outBitStream.Write<uint8_t>(this->m_MusicCues.size());
		for (auto& musicCue : this->m_MusicCues) {
			musicCue.Serialize(outBitStream);
		}

		outBitStream.Write<uint8_t>(this->m_MusicParameters.size());
		for (auto& musicParam : this->m_MusicParameters) {
			musicParam.Serialize(outBitStream);
		}

		outBitStream.Write<uint8_t>(this->m_2DAmbientSounds.size());
		for (auto twoDAmbientSound : this->m_2DAmbientSounds) {
			twoDAmbientSound.Serialize(outBitStream);
		}

		outBitStream.Write<uint8_t>(this->m_3DAmbientSounds.size());
		for (auto threeDAmbientSound : this->m_3DAmbientSounds) {
			threeDAmbientSound.Serialize(outBitStream);
		}

		outBitStream.Write<uint8_t>(this->m_MixerPrograms.size());
		for (auto& mixerProgram : this->m_MixerPrograms) {
			mixerProgram.Serialize(outBitStream);
		}

		if (!bIsInitialUpdate) this->m_Dirty = false;
	}
}

void SoundTriggerComponent::ActivateMusicCue(const std::string& name, float bordemTime) {
	const auto musicCue = std::find_if(this->m_MusicCues.begin(), this->m_MusicCues.end(), [name](const MusicCue& musicCue) {
		return  musicCue.name == name;
		}
	);

	if (musicCue == this->m_MusicCues.end()) {
		this->m_MusicCues.push_back(MusicCue(name, bordemTime));
		this->m_Dirty = true;
		Game::entityManager->SerializeEntity(m_Parent);
	}
}

void SoundTriggerComponent::DeactivateMusicCue(const std::string& name) {
	const auto musicCue = std::find_if(this->m_MusicCues.begin(), this->m_MusicCues.end(), [name](const MusicCue& musicCue) {
		return  musicCue.name == name;
		}
	);

	if (musicCue != this->m_MusicCues.end()) {
		this->m_MusicCues.erase(musicCue);
		this->m_Dirty = true;
		Game::entityManager->SerializeEntity(m_Parent);
	}
}

bool SoundTriggerComponent::MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& soundInfo = reportInfo.info->PushDebug("Sound Trigger");
	soundInfo.PushDebug<AMFIntValue>("Component ID") = GetComponentID();

	if (!m_MusicCues.empty()) {
		auto& cueStates = soundInfo.PushDebug("Music Cue States Info");
		for (const auto& cue : m_MusicCues) {
			auto& cueInfo = cueStates.PushDebug(cue.name);
			cueInfo.PushDebug<AMFIntValue>("Ref Count") = cue.result;
			cueInfo.PushDebug<AMFDoubleValue>("Boredom Time") = cue.boredomTime;
		}
	} else {
		soundInfo.PushDebug("No music cue states");
	}

	if (!m_MusicParameters.empty()) {
		auto& paramStates = soundInfo.PushDebug("Music Param States Info");
		for (const auto& parameter : m_MusicParameters) {
			paramStates.PushDebug(parameter.name).PushDebug<AMFDoubleValue>("Value") = parameter.value;
		}
	} else {
		soundInfo.PushDebug("No music param states");
	}

	if (!m_2DAmbientSounds.empty()) {
		PushAmbientSoundStates(soundInfo, "Ambient 2D Sound State Info", m_2DAmbientSounds);
	} else {
		soundInfo.PushDebug("No ambient 2D sound states");
	}

	// The client labels the 3D sound states "Ambient 2D Sound State Info" as well.
	if (!m_3DAmbientSounds.empty()) {
		PushAmbientSoundStates(soundInfo, "Ambient 2D Sound State Info", m_3DAmbientSounds);
	} else {
		soundInfo.PushDebug("No ambient 3D sound states");
	}

	if (!m_MixerPrograms.empty()) {
		auto& mixerInfo = soundInfo.PushDebug("Mixer Program Info");
		for (const auto& program : m_MixerPrograms) {
			mixerInfo.PushDebug(program.name).PushDebug<AMFIntValue>("Ref Count") = program.result;
		}
	} else {
		soundInfo.PushDebug("No mixer program info");
	}

	return true;
}
