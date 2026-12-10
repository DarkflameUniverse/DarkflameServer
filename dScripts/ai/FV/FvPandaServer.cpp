#include "FvPandaServer.h"
#include "FlagComponent.h"
#include "PetComponent.h"
#include "Character.h"
#include "ePetTamingNotifyType.h"

void FvPandaServer::OnStartup(Entity* self) {
	const auto* petComponent = self->GetComponent<PetComponent>();
	if (petComponent != nullptr && petComponent->GetOwner() == nullptr) {
		self->SetNetworkVar<std::string>(u"pandatamer", std::to_string(self->GetVar<LWOOBJID>(u"tamer")));
		self->AddTimer("killSelf", 45);
	}
}

void FvPandaServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvPandaServer::OnNotifyPetTamingMinigame>();
	registrar.Register<&FvPandaServer::OnTimerDone>();
}

void FvPandaServer::OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event) {
	[[maybe_unused]] Entity* tamer = event.sender;
	[[maybe_unused]] ePetTamingNotifyType type = event.msg.notifyType;
	if (type == ePetTamingNotifyType::BEGIN) {
		self->CancelAllTimers();
	} else if (type == ePetTamingNotifyType::QUIT || type == ePetTamingNotifyType::FAILED) {
		self->Smash();
	} else if (type == ePetTamingNotifyType::SUCCESS) {
		// A tamed panda no longer counts against the spawner's limit or the tamer's one panda (live script)
		self->RemoveFromGroup("pandas");
		self->RemoveFromGroup("panda" + std::to_string(tamer->GetObjectID()));

		auto* const flagComponent = tamer->GetComponent<FlagComponent>();
		if (flagComponent != nullptr) {
			flagComponent->SetFlag(82, true);
		}
	}
}

void FvPandaServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "killSelf") {
		const auto* petComponent = self->GetComponent<PetComponent>();
		if (petComponent != nullptr && petComponent->GetOwner() == nullptr) {
			self->Smash(self->GetObjectID(), eKillType::SILENT);
		}
	}
}
