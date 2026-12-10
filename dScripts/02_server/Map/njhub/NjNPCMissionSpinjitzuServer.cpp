#include "NjNPCMissionSpinjitzuServer.h"
#include "FlagComponent.h"
#include "Character.h"
#include "EntityManager.h"
#include "eMissionState.h"

void NjNPCMissionSpinjitzuServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjNPCMissionSpinjitzuServer::OnMissionDialogueOK>();
}

void NjNPCMissionSpinjitzuServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;

	const auto& element = self->GetVar<std::u16string>(ElementVariable);
	if (missionID == ElementMissions.at(element) && missionState >= eMissionState::READY_TO_COMPLETE) {

		const auto targetID = target->GetObjectID();

		// Wait for an animation to complete and flag that the player has learned spinjitzu
		self->AddCallbackTimer(5.0f, [targetID, element]() {
			auto* target = Game::entityManager->GetEntity(targetID);
			if (target != nullptr) {
				auto* const flagComponent = target->GetComponent<FlagComponent>();
				if (flagComponent != nullptr) {
					flagComponent->SetFlag(ElementFlags.at(element), true);
				}
			}
			});
	}
}
