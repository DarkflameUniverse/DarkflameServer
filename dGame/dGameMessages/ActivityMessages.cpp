#include "ActivityMessages.h"

#include "BitStreamUtils.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "LeaderboardManager.h"
#include "Logger.h"
#include "ScriptedActivityComponent.h"
#include "ShootingGalleryComponent.h"
#include "eReplicaComponentType.h"

#include <cstring>

namespace GameMessages {
	void ActivityStop::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bExit);
		bitStream.Write(bUserCancel);
	}

	bool ActivityStop::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bExit));
		VALIDATE_READ(bitStream.Read(bUserCancel));
		return true;
	}

	void ActivityPause::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bPause);
	}

	bool ActivityPause::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bPause));
		return true;
	}

	void StartActivityTime::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(startTime);
	}

	bool StartActivityTime::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(startTime));
		return true;
	}

	void RequestActivityEnter::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bStart);
		bitStream.Write(userID);
	}

	bool RequestActivityEnter::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bStart));
		VALIDATE_READ(bitStream.Read(userID));
		return true;
	}

	void RequestActivityExit::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bUserCancel);
		bitStream.Write(userID);
	}

	bool RequestActivityExit::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bUserCancel));
		VALIDATE_READ(bitStream.Read(userID));
		return true;
	}

	void EnableActivity::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bEnable);
		bitStream.Write(bFail);
	}

	bool EnableActivity::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bEnable));
		VALIDATE_READ(bitStream.Read(bFail));
		return true;
	}

	void ChoiceBuildSelectionConfirmed::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(index);
		bitStream.Write(user);
	}

	bool ChoiceBuildSelectionConfirmed::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(index));
		VALIDATE_READ(bitStream.Read(user));
		return true;
	}

	void ShowActivityCountdown::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bPlayAdditionalSound);
		bitStream.Write(bPlayCountdownSound);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, sndName);
		bitStream.Write(stateToPlaySoundOn);
	}

	bool ShowActivityCountdown::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bPlayAdditionalSound));
		VALIDATE_READ(bitStream.Read(bPlayCountdownSound));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, sndName));
		VALIDATE_READ(bitStream.Read(stateToPlaySoundOn));
		return true;
	}

	namespace {
		void WritePoint(RakNet::BitStream& bitStream, const NiPoint3& point) {
			bitStream.Write(point.x);
			bitStream.Write(point.y);
			bitStream.Write(point.z);
		}

		bool ReadPoint(RakNet::BitStream& bitStream, NiPoint3& point) {
			return bitStream.Read(point.x) && bitStream.Read(point.y) && bitStream.Read(point.z);
		}
	}

	void MatchResponse::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(response);
	}

	bool MatchResponse::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(response);
	}

	void MatchUpdate::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteNameValueText(bitStream, std::u16string(data.begin(), data.end()));
		bitStream.Write(type);
	}

	bool MatchUpdate::Deserialize(RakNet::BitStream& bitStream) {
		std::u16string wide;
		VALIDATE_READ(BitStreamUtils::ReadNameValueText(bitStream, wide));
		data.assign(wide.begin(), wide.end());
		VALIDATE_READ(bitStream.Read(type));
		return true;
	}

	void MatchRequest::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(activator);
		BitStreamUtils::WriteNameValueText(bitStream, std::u16string(playerChoices.begin(), playerChoices.end()));
		bitStream.Write(type);
		bitStream.Write(value);
	}

	bool MatchRequest::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(activator));
		std::u16string wide;
		VALIDATE_READ(BitStreamUtils::ReadNameValueText(bitStream, wide));
		playerChoices.clear();
		for (const auto character : wide) playerChoices.push_back(character);
		VALIDATE_READ(bitStream.Read(type));
		VALIDATE_READ(bitStream.Read(value));
		return true;
	}

	void RequestActivitySummaryLeaderboardData::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, gameID, 0);
		BitStreamUtils::WriteOptional(bitStream, queryType, 1);
		BitStreamUtils::WriteOptional(bitStream, resultsEnd, 10);
		BitStreamUtils::WriteOptional(bitStream, resultsStart, 0);
		bitStream.Write(targetID);
		bitStream.Write(weekly);
	}

	bool RequestActivitySummaryLeaderboardData::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, gameID, 0));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, queryType, 1));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, resultsEnd, 10));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, resultsStart, 0));
		VALIDATE_READ(bitStream.Read(targetID));
		VALIDATE_READ(bitStream.Read(weekly));
		return true;
	}

	void SendActivitySummaryLeaderboardData::Serialize(RakNet::BitStream& bitStream) const {
		if (leaderboard) leaderboard->Serialize(bitStream);
	}

	void NotifyClientShootingGalleryScore::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(addTime);
		bitStream.Write(score);
		bitStream.Write(targetID);
		WritePoint(bitStream, targetPos);
	}

	bool NotifyClientShootingGalleryScore::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(addTime));
		VALIDATE_READ(bitStream.Read(score));
		VALIDATE_READ(bitStream.Read(targetID));
		VALIDATE_READ(ReadPoint(bitStream, targetPos));
		return true;
	}

	void SetShootingGalleryReticuleEffect::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, cooldownType);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, inRangeType);
	}

	bool SetShootingGalleryReticuleEffect::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, cooldownType));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, inRangeType));
		return true;
	}

	void UpdateShootingGalleryRotation::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(angle);
		WritePoint(bitStream, facing);
		WritePoint(bitStream, muzzlePos);
	}

	bool UpdateShootingGalleryRotation::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(angle));
		VALIDATE_READ(ReadPoint(bitStream, facing));
		VALIDATE_READ(ReadPoint(bitStream, muzzlePos));
		return true;
	}

	void ShootingGalleryFire::Serialize(RakNet::BitStream& bitStream) const {
		WritePoint(bitStream, targetPos);
		bitStream.Write(rotation.w);
		bitStream.Write(rotation.x);
		bitStream.Write(rotation.y);
		bitStream.Write(rotation.z);
	}

	bool ShootingGalleryFire::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(ReadPoint(bitStream, targetPos));
		VALIDATE_READ(bitStream.Read(rotation.w));
		VALIDATE_READ(bitStream.Read(rotation.x));
		VALIDATE_READ(bitStream.Read(rotation.y));
		VALIDATE_READ(bitStream.Read(rotation.z));
		return true;
	}

	void UseLauncher::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, userID, LWOOBJID_EMPTY);
	}

	bool UseLauncher::Deserialize(RakNet::BitStream& bitStream) {
		return BitStreamUtils::ReadOptional(bitStream, userID, LWOOBJID_EMPTY);
	}

	void StopLauncher::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bExit);
		bitStream.Write(bUserCancel);
	}

	bool StopLauncher::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bExit));
		VALIDATE_READ(bitStream.Read(bUserCancel));
		return true;
	}

	void SetActiveProjectileSkill::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(skillID);
	}

	bool SetActiveProjectileSkill::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(skillID);
	}

	void UpdateProjectileLauncherRotation::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(angle);
		WritePoint(bitStream, facing);
		WritePoint(bitStream, muzzlePos);
	}

	bool UpdateProjectileLauncherRotation::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(angle));
		VALIDATE_READ(ReadPoint(bitStream, facing));
		VALIDATE_READ(ReadPoint(bitStream, muzzlePos));
		return true;
	}

	void ActivityStateChangeRequest::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(objectID);
		bitStream.Write(value1);
		bitStream.Write(value2);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, stringValue);
	}

	bool ActivityStateChangeRequest::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(objectID));
		VALIDATE_READ(bitStream.Read(value1));
		VALIDATE_READ(bitStream.Read(value2));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, stringValue));
		return true;
	}

	namespace {
		// The client reads the values straight from the bytes (little endian)
		void Append(std::string& data, const uint32_t value) {
			for (uint32_t shift = 0; shift < 32; shift += 8) data.push_back(static_cast<char>((value >> shift) & 0xFF));
		}

		void Append(std::string& data, const LWOOBJID value) {
			const auto bits = static_cast<uint64_t>(value);
			Append(data, static_cast<uint32_t>(bits & 0xFFFFFFFF));
			Append(data, static_cast<uint32_t>(bits >> 32));
		}

		void Append(std::string& data, const int32_t value) { Append(data, static_cast<uint32_t>(value)); }

		void Append(std::string& data, const float value) {
			uint32_t bits{};
			static_assert(sizeof(bits) == sizeof(value));
			std::memcpy(&bits, &value, sizeof(bits));
			Append(data, bits);
		}

		std::string Update(const eMiniGameUpdate type) {
			std::string data;
			Append(data, static_cast<uint32_t>(type));
			return data;
		}
	}

	void MiniGameUpdateClient::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write<uint32_t>(data.size());
		if (!data.empty()) bitStream.Write(data.data(), static_cast<uint32_t>(data.size()));
	}

	bool MiniGameUpdateClient::Deserialize(RakNet::BitStream& bitStream) {
		uint32_t size{};
		VALIDATE_READ(bitStream.Read(size));
		if (static_cast<uint64_t>(size) * 8 > bitStream.GetNumberOfUnreadBits()) return false;
		data.resize(size);
		if (size != 0) VALIDATE_READ(bitStream.Read(data.data(), size));
		return true;
	}

	std::string MiniGameUpdateClient::TeamSkills(const std::array<int32_t, 5>& skills) {
		auto data = Update(eMiniGameUpdate::TEAM_SKILLS);
		for (const auto skill : skills) Append(data, skill);
		return data;
	}

	std::string MiniGameUpdateClient::TeamScore(const uint32_t teamID, const uint32_t scoreType, const float score) {
		auto data = Update(eMiniGameUpdate::TEAM_SCORE);
		Append(data, teamID);
		Append(data, scoreType);
		Append(data, score);
		return data;
	}

	std::string MiniGameUpdateClient::PlayerScore(const LWOOBJID playerID, const uint32_t scoreType, const float score) {
		auto data = Update(eMiniGameUpdate::PLAYER_SCORE);
		Append(data, playerID);
		Append(data, scoreType);
		Append(data, score);
		return data;
	}

	std::string MiniGameUpdateClient::PlayerTeam(const LWOOBJID playerID, const uint32_t teamID) {
		auto data = Update(eMiniGameUpdate::PLAYER_TEAM);
		Append(data, playerID);
		Append(data, teamID);
		return data;
	}

	std::string MiniGameUpdateClient::SwapTeams() {
		return Update(eMiniGameUpdate::SWAP_TEAMS);
	}

	std::string MiniGameUpdateClient::RemovePlayer(const LWOOBJID playerID) {
		auto data = Update(eMiniGameUpdate::REMOVE_PLAYER);
		Append(data, playerID);
		return data;
	}

	std::string MiniGameUpdateClient::TeamColor(const uint32_t teamID, const int32_t color) {
		auto data = Update(eMiniGameUpdate::TEAM_COLOR);
		Append(data, teamID);
		Append(data, color);
		return data;
	}

	std::string MiniGameUpdateClient::Parameters(const uint32_t numTeams, const uint32_t playersPerTeam) {
		auto data = Update(eMiniGameUpdate::PARAMETERS);
		Append(data, numTeams);
		Append(data, playersPerTeam);
		return data;
	}

	std::string MiniGameUpdateClient::TeamScores(const uint32_t teamID, const std::array<float, 10>& scores) {
		auto data = Update(eMiniGameUpdate::TEAM_SCORES);
		Append(data, teamID);
		for (const auto score : scores) Append(data, score);
		return data;
	}

	std::string MiniGameUpdateClient::PlayerScores(const LWOOBJID playerID, const std::array<float, 10>& scores) {
		auto data = Update(eMiniGameUpdate::PLAYER_SCORES);
		Append(data, playerID);
		for (const auto score : scores) Append(data, score);
		return data;
	}
}
