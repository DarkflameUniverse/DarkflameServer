#include "VeEpsilonServer.h"
#include "FlagComponent.h"
#include "Character.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "eMissionState.h"
#include "Entity.h"

void VeEpsilonServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&VeEpsilonServer::OnMissionDialogueOK>();
}

void VeEpsilonServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	auto* const flagComponent = target->GetComponent<FlagComponent>();
	if (flagComponent == nullptr)
		return;

	// Resets the player flags that track which consoles they've used
	if ((missionID == m_ConsoleMissionID || missionID == m_ConsoleRepeatMissionID)
		&& (missionState == eMissionState::AVAILABLE || missionState == eMissionState::COMPLETE_AVAILABLE)) {

		for (auto i = 0; i < 10; i++) {
			flagComponent->SetFlag(m_ConsoleBaseFlag + i, false);
		}
	}

	// Notify the client that all objects have updated
	self->AddCallbackTimer(3.0f, [this]() {
		for (const auto* console : Game::entityManager->GetEntitiesInGroup(m_ConsoleGroup)) {
			GameMessages::NotifyClientObject(console->GetObjectID(), u"").Send(UNASSIGNED_SYSTEM_ADDRESS);
		}
		});
}
