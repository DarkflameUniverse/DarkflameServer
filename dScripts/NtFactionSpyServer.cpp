#include "NtFactionSpyServer.h"
#include "FlagComponent.h"
#include "GeneralUtils.h"
#include "Character.h"
#include "ProximityMonitorComponent.h"
#include "InventoryComponent.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"
#include "eCinematicEvent.h"
#include "ePlayerFlag.h"

void NtFactionSpyServer::OnStartup(Entity* self) {
	SetVariables(self);

	// Set the proximity to sense later
	auto* proximityMonitor = self->GetComponent<ProximityMonitorComponent>();
	if (proximityMonitor == nullptr) {
		proximityMonitor = self->AddComponent<ProximityMonitorComponent>(-1, -1, -1);
	}

	proximityMonitor->SetProximityRadius(self->GetVar<float_t>(m_SpyProximityVariable), m_ProximityName);
}

void NtFactionSpyServer::SetVariables(Entity* self) {
	self->SetVar<float_t>(m_SpyProximityVariable, 0.0f);
	self->SetVar<SpyData>(m_SpyDataVariable, {});
	self->SetVar<std::vector<SpyDialogue>>(m_SpyDialogueTableVariable, {});

	// If there's an alternating conversation, indices should be provided using the conversationID variables
	self->SetVar<std::vector<LWOOBJID>>(m_SpyCinematicObjectsVariable, { self->GetObjectID() });
}

void NtFactionSpyServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtFactionSpyServer::OnProximityUpdate>();
	registrar.Register<&NtFactionSpyServer::OnCinematicUpdate>();
}

void NtFactionSpyServer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name == m_ProximityName && status == "ENTER" && IsSpy(self, entering)) {
		auto cinematic = self->GetVar<std::u16string>(m_SpyCinematicVariable);
		if (!cinematic.empty()) {

			// Save the root of this cinematic so we can identify updates later
			auto cinematicSplit = GeneralUtils::SplitString(cinematic, u'_');
			if (!cinematicSplit.empty()) {
				self->SetVar<std::u16string>(m_CinematicRootVariable, cinematicSplit.at(0));
			}

			GameMessages::PlayCinematic playCinematic;
			playCinematic.target = entering->GetObjectID();
			playCinematic.pathName = cinematic;
			playCinematic.allowGhostUpdates = true;
			playCinematic.bCloseMultiInteract = true;
			playCinematic.bSendServerNotify = true;
			playCinematic.Send(entering->GetSystemAddress());
		}
	}
}

bool NtFactionSpyServer::IsSpy(Entity* self, Entity* possibleSpy) {
	auto spyData = self->GetVar<SpyData>(m_SpyDataVariable);
	if (!spyData.missionID || !spyData.flagID || !spyData.itemID)
		return false;

	auto* missionComponent = possibleSpy->GetComponent<MissionComponent>();
	auto* inventoryComponent = possibleSpy->GetComponent<InventoryComponent>();
	auto* const flagComponent = possibleSpy->GetComponent<FlagComponent>();

	// A player is a spy if they have the spy mission, have the spy equipment equipped and don't have the spy flag set yet
	return missionComponent != nullptr && missionComponent->GetMissionState(spyData.missionID) == eMissionState::ACTIVE
		&& inventoryComponent != nullptr && inventoryComponent->IsEquipped(spyData.itemID)
		&& flagComponent != nullptr && !flagComponent->GetFlag(spyData.flagID);
}

void NtFactionSpyServer::OnCinematicUpdate(Entity* self, GameMessages::CinematicUpdateEvent& gameMsg) {
	[[maybe_unused]] Entity* sender = gameMsg.sender;
	[[maybe_unused]] eCinematicEvent event = gameMsg.msg.event;
	[[maybe_unused]] const std::u16string& pathName = gameMsg.msg.pathName;
	[[maybe_unused]] float_t pathTime = gameMsg.msg.pathTime;
	[[maybe_unused]] float_t totalTime = gameMsg.msg.overallTime;
	[[maybe_unused]] int32_t waypoint = gameMsg.msg.waypoint;

	const auto& cinematicRoot = self->GetVar<std::u16string>(m_CinematicRootVariable);
	auto pathNameCopy = std::u16string(pathName); // Mutable copy
	auto pathSplit = GeneralUtils::SplitString(pathNameCopy, u'_');

	// Make sure we have a path of type <root>_<index>
	if (pathSplit.size() >= 2) {
		auto pathRoot = pathSplit.at(0);
		auto pathIndex = GeneralUtils::TryParse(GeneralUtils::UTF16ToWTF8(pathSplit.at(1)), -1) - 1;
		const auto& dialogueTable = self->GetVar<std::vector<SpyDialogue>>(m_SpyDialogueTableVariable);

		// Make sure we're listening to the root we're interested in
		if (pathRoot == cinematicRoot) {
			if (event == eCinematicEvent::STARTED && pathIndex >= 0 && pathIndex < dialogueTable.size()) {

				// If the cinematic started, show part of the conversation
				GameMessages::NotifyClientObject(self->GetObjectID(), m_SpyDialogueNotification, 0, 0, ParamObjectForConversationID(self, dialogueTable.at(pathIndex).conversationID), dialogueTable.at(pathIndex).token).Send(sender->GetSystemAddress());

			} else if (event == eCinematicEvent::ENDED && pathIndex >= dialogueTable.size() - 1) {
				auto spyData = self->GetVar<SpyData>(m_SpyDataVariable);
				auto* const flagComponent = sender->GetComponent<FlagComponent>();
				if (flagComponent != nullptr) {
					flagComponent->SetFlag(spyData.flagID, true);
				}
			}
		}
	}
}

LWOOBJID NtFactionSpyServer::ParamObjectForConversationID(Entity* self, uint32_t conversationID) {
	auto paramObjects = self->GetVar<std::vector<LWOOBJID>>(m_SpyCinematicObjectsVariable);
	auto index = conversationID >= paramObjects.size() ? paramObjects.size() - 1 : conversationID;
	return paramObjects.at(index);
}
