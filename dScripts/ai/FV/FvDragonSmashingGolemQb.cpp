#include "FvDragonSmashingGolemQb.h"
#include "GameMessages.h"
#include "EntityManager.h"
#include "RenderComponent.h"
#include "Entity.h"
#include "eQuickBuildState.h"

void FvDragonSmashingGolemQb::OnStartup(Entity* self) {
	self->AddTimer("GolemBreakTimer", 10.5f);
}

void FvDragonSmashingGolemQb::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvDragonSmashingGolemQb::OnTimerDone>();
	registrar.Register<&FvDragonSmashingGolemQb::OnQuickBuildNotifyState>();
}

void FvDragonSmashingGolemQb::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "GolemBreakTimer") {
		self->Smash();
	}
}

void FvDragonSmashingGolemQb::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] eQuickBuildState state = event.msg.state;
	if (state == eQuickBuildState::COMPLETED) {
		RenderComponent::PlayAnimation(self, u"dragonsmash");

		const auto dragonId = self->GetVar<LWOOBJID>(u"Dragon");

		auto* dragon = Game::entityManager->GetEntity(dragonId);

		if (dragon != nullptr) {
			dragon->OnFireEventServerSide(self, "rebuildDone");
		}

		self->CancelTimer("GolemBreakTimer");
		self->AddTimer("GolemBreakTimer", 10.5f);
	}
}
