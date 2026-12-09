#include "PetFromObjectServer.h"
#include "PetComponent.h"
#include "ePetTamingNotifyType.h"
#include "ObjectMessages.h"

void PetFromObjectServer::OnStartup(Entity* self) {
	self->SetNetworkVar(u"pettamer", std::to_string(self->GetVar<LWOOBJID>(u"tamer")));
	self->AddTimer("killSelf", 45.0f);
}

void PetFromObjectServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PetFromObjectServer::OnTimerDone>();
	registrar.Register<&PetFromObjectServer::OnNotifyPetTamingMinigame>();
}

void PetFromObjectServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "killSelf") {
		const auto* petComponent = self->GetComponent<PetComponent>();
		if (petComponent == nullptr || petComponent->GetOwner() != nullptr)
			return;
		self->Smash(self->GetObjectID(), eKillType::SILENT);
	}
}

void PetFromObjectServer::OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event) {
	[[maybe_unused]] Entity* tamer = event.sender;
	[[maybe_unused]] ePetTamingNotifyType type = event.msg.notifyType;
	switch (type) {
	case ePetTamingNotifyType::BEGIN:
		self->CancelAllTimers();
		break;
	case ePetTamingNotifyType::QUIT:
	case ePetTamingNotifyType::FAILED:
		self->Smash(self->GetObjectID(), eKillType::SILENT);
		break;
	case ePetTamingNotifyType::SUCCESS:
		// TODO: Remove from groups?
		GameMessages::NotifyClientObject(self->GetObjectID(), u"UpdateSuccessPicking", 0, 0, tamer->GetObjectID(), "").Send(UNASSIGNED_SYSTEM_ADDRESS);
	default:
		break;
	}
}
