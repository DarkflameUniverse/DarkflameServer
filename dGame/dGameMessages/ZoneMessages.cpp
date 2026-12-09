#include "ZoneMessages.h"
#include "Logger.h"
#include "MovementMessages.h"
#include "MissionMessages.h"

#include "BitStreamUtils.h"
#include "CDClientManager.h"
#include "Character.h"
#include "CDClientManager.h"
#include "CDLevelProgressionLookupTable.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GhostComponent.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "LevelProgressionComponent.h"
#include "MiniGameControlComponent.h"
#include "RacingControlComponent.h"
#include "WorldMigration.h"
#include "BrickByBrick.h"
#include "PropertyManagementComponent.h"
#include "dConfig.h"
#include "dZoneManager.h"
#include "eReplicaComponentType.h"
#include "eTriggerEventType.h"
#include "ePlayerFlag.h"

#include <sstream>

namespace GameMessages {
	void PlayerLoaded::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(playerID);
	}

	bool PlayerLoaded::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(playerID);
	}

	void SendDoneLoading(const LWOOBJID player, const NiPoint3& savedCheckpoint, const NiPoint3& spawnPosition, const NiQuaternion& spawnRotation, const SystemAddress& sysAddr) {
		ServerDoneLoadingAllObjects doneLoading;
		doneLoading.target = player;
		doneLoading.SendToClient(sysAddr);

		PlayerReachedRespawnCheckpoint checkpoint;
		checkpoint.target = player;
		const bool hasSavedCheckpoint = savedCheckpoint != NiPoint3Constant::ZERO;
		checkpoint.pos = hasSavedCheckpoint ? savedCheckpoint : spawnPosition;
		checkpoint.rot = hasSavedCheckpoint ? QuatUtils::IDENTITY : spawnRotation;
		checkpoint.SendToClient(sysAddr);
	}

	void SendPlayerReady(const LWOOBJID player, const LWOOBJID zoneControl, const SystemAddress& sysAddr) {
		PlayerReady playerReady;
		playerReady.target = player;
		playerReady.SendToClient(sysAddr);
		if (zoneControl == LWOOBJID_EMPTY) return;
		playerReady.target = zoneControl;
		playerReady.SendToClient(sysAddr);
	}

	void ReadyForUpdates::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(objectID);
	}

	bool ReadyForUpdates::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(objectID);
	}

	namespace {
		template<typename Msg>
		void WriteTransfer(RakNet::BitStream& bitStream, const Msg& msg, const bool first) {
			bitStream.Write(first);
			BitStreamUtils::WriteOptional<LWOCLONEID>(bitStream, msg.cloneID, 0);
			BitStreamUtils::WriteOptional(bitStream, msg.posX, std::numeric_limits<float>::max());
			BitStreamUtils::WriteOptional(bitStream, msg.posY, std::numeric_limits<float>::max());
			BitStreamUtils::WriteOptional(bitStream, msg.posZ, std::numeric_limits<float>::max());
			BitStreamUtils::WriteOptional(bitStream, msg.rotW, 1.0f);
			BitStreamUtils::WriteOptional(bitStream, msg.rotX, 0.0f);
			BitStreamUtils::WriteOptional(bitStream, msg.rotY, 0.0f);
			BitStreamUtils::WriteOptional(bitStream, msg.rotZ, 0.0f);
			BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, msg.spawnPoint);
			bitStream.Write(msg.ucInstanceType);
			BitStreamUtils::WriteOptional<LWOMAPID>(bitStream, msg.zoneID, 0);
		}

		template<typename Msg>
		bool ReadTransfer(RakNet::BitStream& bitStream, Msg& msg, bool& first) {
			VALIDATE_READ(bitStream.Read(first));
			VALIDATE_READ(BitStreamUtils::ReadOptional<LWOCLONEID>(bitStream, msg.cloneID, 0));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.posX, std::numeric_limits<float>::max()));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.posY, std::numeric_limits<float>::max()));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.posZ, std::numeric_limits<float>::max()));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.rotW, 1.0f));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.rotX, 0.0f));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.rotY, 0.0f));
			VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, msg.rotZ, 0.0f));
			VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, msg.spawnPoint));
			VALIDATE_READ(bitStream.Read(msg.ucInstanceType));
			VALIDATE_READ(BitStreamUtils::ReadOptional<LWOMAPID>(bitStream, msg.zoneID, 0));
			return true;
		}
	}

	void TransferToZone::Serialize(RakNet::BitStream& bitStream) const {
		WriteTransfer(bitStream, *this, bCheckTransferAllowed);
	}

	bool TransferToZone::Deserialize(RakNet::BitStream& bitStream) {
		return ReadTransfer(bitStream, *this, bCheckTransferAllowed);
	}

	void TransferToZoneCheckedIM::Serialize(RakNet::BitStream& bitStream) const {
		WriteTransfer(bitStream, *this, bIsThereaQueue);
	}

	bool TransferToZoneCheckedIM::Deserialize(RakNet::BitStream& bitStream) {
		return ReadTransfer(bitStream, *this, bIsThereaQueue);
	}

	void SendZoneTransferNotice(const LWOOBJID player, const LWOMAPID zoneID, const LWOCLONEID cloneID, const std::u16string& spawnPoint, const SystemAddress& sysAddr) {
		NotifyClientFlagChange flag;
		flag.target = player;
		flag.iFlagID = static_cast<uint32_t>(ePlayerFlag::BEGINNING_ZONE_SUMMARY_DISPLAYED);
		flag.bFlag = true;
		flag.SendToClient(sysAddr);

		TransferToZone transfer;
		transfer.target = player;
		transfer.bCheckTransferAllowed = true;
		transfer.cloneID = cloneID;
		transfer.spawnPoint = spawnPoint;
		transfer.zoneID = zoneID;
		transfer.SendToClient(sysAddr);

		TransferToZoneCheckedIM checked;
		checked.target = player;
		checked.bIsThereaQueue = false;
		checked.cloneID = cloneID;
		checked.spawnPoint = spawnPoint;
		checked.zoneID = zoneID;
		checked.SendToClient(sysAddr);

		flag.bFlag = false;
		flag.SendToClient(sysAddr);
	}

	void InvalidZoneTransferList::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, customerFeedbackURL);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, invalidMapTransferList);
		bitStream.Write(bCustomerFeedbackOnExit);
		bitStream.Write(bCustomerFeedbackOnInvalidMapTransfer);
	}

	bool InvalidZoneTransferList::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, customerFeedbackURL));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, invalidMapTransferList));
		VALIDATE_READ(bitStream.Read(bCustomerFeedbackOnExit));
		VALIDATE_READ(bitStream.Read(bCustomerFeedbackOnInvalidMapTransfer));
		return true;
	}

	void DisplayZoneSummary::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(isPropertyMap);
		bitStream.Write(isZoneStart);
		BitStreamUtils::WriteOptional(bitStream, sender, LWOOBJID_EMPTY);
	}

	bool DisplayZoneSummary::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(isPropertyMap));
		VALIDATE_READ(bitStream.Read(isZoneStart));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, sender, LWOOBJID_EMPTY));
		return true;
	}

	void ZoneSummaryDismissed::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(playerID);
	}

	bool ZoneSummaryDismissed::Deserialize(RakNet::BitStream& bitStream) {
		return bitStream.Read(playerID);
	}

	void ZoneSummaryDismissed::Handle(Entity& entity, const SystemAddress& sysAddr) {
		auto* player = Game::entityManager->GetEntity(playerID);
		entity.TriggerEvent(eTriggerEventType::ZONE_SUMMARY_DISMISSED, player);
	}

	void ChangeObjectWorldState::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, newState, eObjectWorldState::INWORLD);
	}

	bool ChangeObjectWorldState::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, newState, eObjectWorldState::INWORLD));
		return true;
	}

	void LocalizedAnnouncementServerToSingleClient::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteNameValueText(bitStream, bodyParams);
		bitStream.Write(bForceOpenChatBox);
		bitStream.Write(bShowAnnouncement);
		bitStream.Write(bShowInChat);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, body);
		BitStreamUtils::WriteLengthPrefixed<uint32_t>(bitStream, title);
		BitStreamUtils::WriteNameValueText(bitStream, titleParams);
	}

	bool LocalizedAnnouncementServerToSingleClient::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadNameValueText(bitStream, bodyParams));
		VALIDATE_READ(bitStream.Read(bForceOpenChatBox));
		VALIDATE_READ(bitStream.Read(bShowAnnouncement));
		VALIDATE_READ(bitStream.Read(bShowInChat));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, body));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed<uint32_t>(bitStream, title));
		VALIDATE_READ(BitStreamUtils::ReadNameValueText(bitStream, titleParams));
		return true;
	}
}
