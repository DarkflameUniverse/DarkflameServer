#include "NtSleepingGuard.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "RenderComponent.h"

void NtSleepingGuard::OnStartup(Entity* self) {
	self->SetNetworkVar<bool>(u"asleep", true);
}

void NtSleepingGuard::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtSleepingGuard::OnEmoteReceived>();
	registrar.Register<&NtSleepingGuard::OnTimerDone>();
}

void NtSleepingGuard::OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg) {
	[[maybe_unused]] const int32_t emote = msg.emoteID;
	[[maybe_unused]] Entity* target = Game::entityManager->GetEntity(msg.senderID);
	if (!self->GetNetworkVar<bool>(u"asleep"))
		return;

	// Check if emote is in m_ValidEmotes
	if (std::find(m_ValidEmotes.begin(), m_ValidEmotes.end(), emote) == m_ValidEmotes.end())
		return;

	// Set asleep to false
	self->SetNetworkVar<bool>(u"asleep", false);

	RenderComponent::PlayAnimation(self, u"greet");

	auto* missionComponent = target->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		missionComponent->CompleteMission(1346);
	}

	self->AddTimer("AsleepAgain", 5.0f);
}

void NtSleepingGuard::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "AsleepAgain") {
		self->SetNetworkVar<bool>(u"asleep", true);
	}
}
