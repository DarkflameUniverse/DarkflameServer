#include "PlayerMessages.h"

#include "PlayerManager.h"

#include "Logger.h"
#include "BitStreamUtils.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DashboardNotify.h"
#include "Database.h"
#include "Entity.h"
#include "GeneralUtils.h"
#include "IBugReports.h"
#include "PlayerReports.h"
#include "SlashCommandHandler.h"

namespace GameMessages {
	void UpdateChatMode::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(level);
	}

	bool UpdateChatMode::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(level);
	}

	void SetGMLevel::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bOverride);
		bitStream.Write(level);
	}

	bool SetGMLevel::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bOverride));
		VALIDATE_READ(bitStream.Read(level));
		return true;
	}

	void ModifyLEGOScore::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(score);
		BitStreamUtils::WriteOptional(bitStream, sourceType, eLootSourceType::NONE);
	}

	bool ModifyLEGOScore::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(score));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sourceType, eLootSourceType::NONE));
		return true;
	}

	void SetCurrency::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(currency);
		BitStreamUtils::WriteOptional(bitStream, lootType, LOOTTYPE_NONE);
		bitStream.Write(position.x);
		bitStream.Write(position.y);
		bitStream.Write(position.z);
		BitStreamUtils::WriteOptional(bitStream, sourceLOT, LOT_NULL);
		BitStreamUtils::WriteOptional(bitStream, sourceID, LWOOBJID_EMPTY);
		BitStreamUtils::WriteOptional(bitStream, sourceTradeID, LWOOBJID_EMPTY);
		BitStreamUtils::WriteOptional(bitStream, sourceType, eLootSourceType::NONE);
	}

	bool SetCurrency::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(currency));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, lootType, LOOTTYPE_NONE));
		VALIDATE_READ(bitStream.Read(position.x));
		VALIDATE_READ(bitStream.Read(position.y));
		VALIDATE_READ(bitStream.Read(position.z));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sourceLOT, LOT_NULL));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sourceID, LWOOBJID_EMPTY));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sourceTradeID, LWOOBJID_EMPTY));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sourceType, eLootSourceType::NONE));
		return true;
	}

	void UpdateReputation::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(reputation);
	}

	bool UpdateReputation::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(reputation);
	}

	void SetTooltipFlag::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bFlag);
		bitStream.Write(iToolTip);
	}

	bool SetTooltipFlag::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bFlag));
		VALIDATE_READ(bitStream.Read(iToolTip));
		return true;
	}

	void SetLastCustomBuild::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteLengthPrefixed(bitStream, tokenizedLOTList);
	}

	bool SetLastCustomBuild::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed(bitStream, tokenizedLOTList));
		return true;
	}

	void ToggleGMInvis::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bStateOut);
	}

	bool ToggleGMInvis::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(bStateOut);
	}

	void PickupCurrency::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(currency);
		bitStream.Write(position.x);
		bitStream.Write(position.y);
		bitStream.Write(position.z);
	}

	bool PickupCurrency::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(currency));
		VALIDATE_READ(bitStream.Read(position.x));
		VALIDATE_READ(bitStream.Read(position.y));
		VALIDATE_READ(bitStream.Read(position.z));
		return true;
	}

	void ModifyPlayerZoneStatistic::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bSet);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, statName);
		BitStreamUtils::WriteOptional(bitStream, statValue, 0);
		BitStreamUtils::WriteOptional(bitStream, zoneID, LWOMAPID_INVALID);
	}

	bool ModifyPlayerZoneStatistic::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bSet));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, statName));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, statValue, 0));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, zoneID, LWOMAPID_INVALID));
		return true;
	}

	void UpdatePlayerStatistic::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(updateID);
		BitStreamUtils::WriteOptional<int64_t>(bitStream, updateValue, 1);
	}

	bool UpdatePlayerStatistic::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(updateID));
		VALIDATE_READ(BitStreamUtils::ReadOptional<int64_t>(bitStream, updateValue, 1));
		return true;
	}

	void ParseChatMessage::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(iClientState);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, wsString);
	}

	bool ParseChatMessage::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(iClientState));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, wsString));
		return true;
	}

	void ReportBug::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, body);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, clientVersion);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, otherPlayerID);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, selection);
	}

	bool ReportBug::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, body));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, clientVersion));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, otherPlayerID));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, selection));
		return true;
	}

	void VerifyAck::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bDifferent);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, sBitStream);
		BitStreamUtils::WriteOptional<uint32_t>(bitStream, uiHandle, 0);
	}

	bool VerifyAck::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bDifferent));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, sBitStream));
		VALIDATE_READ(BitStreamUtils::ReadOptional<uint32_t>(bitStream, uiHandle, 0));
		return true;
	}

	void Help::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(helpId);
	}

	bool Help::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(helpId);
	}

	void DisplayGuildCreateBox::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bShow);
	}

	bool DisplayGuildCreateBox::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(bShow);
	}
}
