#include "MissionMessages.h"

#include "BitStreamUtils.h"
#include "CDPlayerFlagsTable.h"
#include "Character.h"
#include "CppScripts.h"
#include "dConfig.h"
#include "eMissionLockState.h"
#include "eMissionState.h"
#include "eMissionTaskType.h"
#include "ePlayerFlag.h"
#include "eReplicaComponentType.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "Logger.h"
#include "Mission.h"
#include "CollectibleComponent.h"
#include "MissionComponent.h"
#include "MissionOfferComponent.h"
#include "EffectsMessages.h"

namespace GameMessages {
	void OfferMission::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(missionID);
		bitStream.Write(offerer);
	}

	bool OfferMission::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(offerer));
		return true;
	}

	void RespondToMission::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(missionID);
		bitStream.Write(playerID);
		bitStream.Write(receiver);
		BitStreamUtils::WriteOptional(bitStream, rewardItem, LOT_NULL);
	}

	bool RespondToMission::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(playerID));
		VALIDATE_READ(bitStream.Read(receiver));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, rewardItem, LOT_NULL));
		return true;
	}

	void NotifyMission::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(missionID);
		bitStream.Write(missionState);
		bitStream.Write(sendingRewards);
	}

	bool NotifyMission::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(missionState));
		VALIDATE_READ(bitStream.Read(sendingRewards));
		return true;
	}

	void NotifyMissionTask::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(missionID);
		bitStream.Write(taskMask);
		bitStream.Write<uint8_t>(updates.size());
		for (const auto update : updates) bitStream.Write(update);
	}

	bool NotifyMissionTask::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(taskMask));
		uint8_t count{};
		VALIDATE_READ(bitStream.Read(count));
		updates.resize(count);
		for (auto& update : updates) VALIDATE_READ(bitStream.Read(update));
		return true;
	}

	void ResetMissions::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, missionID, -1);
	}

	bool ResetMissions::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, missionID, -1));
		return true;
	}

	void MissionDialogueOK::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bIsComplete);
		bitStream.Write(iMissionState);
		bitStream.Write(missionID);
		bitStream.Write(responder);
	}

	bool MissionDialogueOK::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bIsComplete));
		VALIDATE_READ(bitStream.Read(iMissionState));
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(responder));
		return true;
	}

	void MissionDialogueCancelled::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bIsComplete);
		bitStream.Write(iMissionState);
		bitStream.Write(missionID);
		bitStream.Write(responder);
	}

	bool MissionDialogueCancelled::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bIsComplete));
		VALIDATE_READ(bitStream.Read(iMissionState));
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(responder));
		return true;
	}

	void RequestLinkedMission::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(playerID);
		bitStream.Write(missionID);
		bitStream.Write(bMissionOffered);
	}

	bool RequestLinkedMission::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(playerID));
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(bMissionOffered));
		return true;
	}

	void SetFlag::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bFlag);
		bitStream.Write(iFlagID);
	}

	bool SetFlag::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bFlag));
		VALIDATE_READ(bitStream.Read(iFlagID));
		return true;
	}

	void NotifyClientFlagChange::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bFlag);
		bitStream.Write(iFlagID);
	}

	bool NotifyClientFlagChange::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bFlag));
		VALIDATE_READ(bitStream.Read(iFlagID));
		return true;
	}

	void HasBeenCollected::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(playerID);
	}

	bool HasBeenCollected::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(playerID));
		return true;
	}

	void HasBeenCollected::Handle(Entity& entity, const SystemAddress& sysAddr) {
		Entity* player = Game::entityManager->GetEntity(playerID);
		if (!player || entity.GetCollectibleID() == 0) return;

		// Collectibles of a mission to accept only count while the player has it
		const auto* const collectible = entity.GetComponent<CollectibleComponent>();
		if (collectible && !collectible->CountsFor(*player)) return;

		MissionComponent* missionComponent = static_cast<MissionComponent*>(player->GetComponent(eReplicaComponentType::MISSION));
		if (missionComponent) {
			missionComponent->Progress(eMissionTaskType::COLLECTION, entity.GetLOT(), entity.GetObjectID());
		}
	}

	SetMissionTypeState::SetMissionTypeState() : NetGameMsg(MessageType::Game::SET_MISSION_TYPE_STATE), state{ eMissionLockState::NEW } {}

	void SetMissionTypeState::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, state, eMissionLockState::NEW);
		BitStreamUtils::WriteLengthPrefixed(bitStream, subtype);
		BitStreamUtils::WriteLengthPrefixed(bitStream, type);
	}

	bool SetMissionTypeState::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, state, eMissionLockState::NEW));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed(bitStream, subtype));
		VALIDATE_READ(BitStreamUtils::ReadLengthPrefixed(bitStream, type));
		return true;
	}

	void SetMissionViewed::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(missionID);
		bitStream.Write(viewed);
	}

	bool SetMissionViewed::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(missionID));
		VALIDATE_READ(bitStream.Read(viewed));
		return true;
	}

	void NotifyLevelRewards::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(level);
		bitStream.Write(sendingRewards);
	}

	bool NotifyLevelRewards::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(level));
		VALIDATE_READ(bitStream.Read(sendingRewards));
		return true;
	}
}
