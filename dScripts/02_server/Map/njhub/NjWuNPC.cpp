#include "NjWuNPC.h"
#include "FlagComponent.h"
#include "MissionComponent.h"
#include "Character.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "eMissionState.h"
#include "ePlayerFlag.h"

void NjWuNPC::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	AmTemplateSkillVolume::RegisterMessages(registrar);
	registrar.Register<&NjWuNPC::OnMissionDialogueOK>();
}

void NjWuNPC::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;

	// The Dragon statue daily mission
	if (missionID == m_MainDragonMissionID) {
		auto* const flagComponent = target->GetComponent<FlagComponent>();
		auto* missionComponent = target->GetComponent<MissionComponent>();
		if (flagComponent == nullptr || missionComponent == nullptr)
			return;

		switch (missionState) {
		case eMissionState::AVAILABLE:
		case eMissionState::COMPLETE_AVAILABLE:
		{
			// Reset the sub missions
			for (const auto& subMissionID : m_SubDragonMissionIDs) {
				missionComponent->RemoveMission(subMissionID);
				missionComponent->AcceptMission(subMissionID);
			}

			flagComponent->SetFlag(ePlayerFlag::NJ_WU_SHOW_DAILY_CHEST, false);

			// Hide the chest
			for (auto* chest : Game::entityManager->GetEntitiesInGroup(m_DragonChestGroup)) {
				GameMessages::NotifyClientObject(chest->GetObjectID(), m_ShowChestNotification, 0, -1, target->GetObjectID(), "").Send(target->GetSystemAddress());
			}

			return;
		}
		case eMissionState::READY_TO_COMPLETE:
		case eMissionState::COMPLETE_READY_TO_COMPLETE:
		{
			flagComponent->SetFlag(ePlayerFlag::NJ_WU_SHOW_DAILY_CHEST, true);

			// Show the chest
			for (auto* chest : Game::entityManager->GetEntitiesInGroup(m_DragonChestGroup)) {
				GameMessages::NotifyClientObject(chest->GetObjectID(), m_ShowChestNotification, 1, -1, target->GetObjectID(), "").Send(target->GetSystemAddress());
			}

			auto playerID = target->GetObjectID();
			self->AddCallbackTimer(5.0f, [this, playerID]() {
				auto* player = Game::entityManager->GetEntity(playerID);
				if (player == nullptr)
					return;

				// Stop the dragon effects
				for (auto* dragon : Game::entityManager->GetEntitiesInGroup(m_DragonStatueGroup)) {
					GameMessages::StopFXEffect(dragon->GetObjectID(), true, "on").Send(UNASSIGNED_SYSTEM_ADDRESS);
				}
				});
		}
		default:
			return;
		}
	}
}
