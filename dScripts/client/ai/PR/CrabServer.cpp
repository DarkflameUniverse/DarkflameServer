#include "CrabServer.h"
#include "PetComponent.h"
#include "ePetTamingNotifyType.h"

void CrabServer::OnStartup(Entity* self) {
	auto* petComponent = self->GetComponent<PetComponent>();
	if (petComponent == nullptr || petComponent->GetOwner() != nullptr)
		return;

	// Triggers the local crab script for taming etc.
	auto tamer = self->GetVar<LWOOBJID>(u"tamer");
	// Client compares this with player:GetID() which is a string, so we'll have to give it a string
	self->SetNetworkVar(u"crabtamer", std::to_string(tamer));

	// Kill if the player decides that the crab is not worthy
	self->AddTimer("killself", 45.0f);
}

void CrabServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&CrabServer::OnTimerDone>();
	registrar.Register<&CrabServer::OnNotifyPetTamingMinigame>();
}

void CrabServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "killself") {

		// Don't accidentally kill a pet that is already owned
		auto* petComponent = self->GetComponent<PetComponent>();
		if (petComponent == nullptr || petComponent->GetOwner() != nullptr)
			return;

		self->Smash(self->GetObjectID(), eKillType::SILENT);
	}
}

void CrabServer::OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event) {
	[[maybe_unused]] Entity* tamer = event.sender;
	[[maybe_unused]] ePetTamingNotifyType type = event.msg.notifyType;
	if (type == ePetTamingNotifyType::BEGIN) {
		self->CancelTimer("killself");
	} else if (type == ePetTamingNotifyType::QUIT || type == ePetTamingNotifyType::FAILED) {
		self->Smash(self->GetObjectID(), eKillType::SILENT);
	} else if (type == ePetTamingNotifyType::SUCCESS) {
		auto* petComponent = self->GetComponent<PetComponent>();
		if (petComponent == nullptr)
			return;
		// The live script takes the tamed crab out of its tamer's group
		self->RemoveFromGroup("crab" + std::to_string(tamer->GetObjectID()));
		// Command the pet to the player as it may otherwise go to its spawn point which is non existant
		// petComponent->Command(NiPoint3Constant::ZERO, LWOOBJID_EMPTY, 6, 202, true);
	}
}
