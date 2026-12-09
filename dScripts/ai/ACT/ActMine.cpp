#include "ActMine.h"
#include "SkillComponent.h"
#include "DestroyableComponent.h"
#include "QuickBuildComponent.h"
#include "EffectsMessages.h"

void ActMine::OnStartup(Entity* self) {
	self->SetVar(u"QuickBuildComplete", false);
	self->SetProximityRadius(MINE_RADIUS, "mineRadius");
}

void ActMine::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ActMine::OnQuickBuildNotifyState>();
	registrar.Register<&ActMine::OnProximityUpdate>();
	registrar.Register<&ActMine::OnTimerDone>();
}

void ActMine::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] eQuickBuildState state = event.msg.state;
	if (state == eQuickBuildState::COMPLETED) {
		auto* rebuild = self->GetComponent<QuickBuildComponent>();
		if (rebuild) {
			auto* builder = rebuild->GetBuilder();
			self->SetVar(u"Builder", builder->GetObjectID());
		}

		self->SetVar(u"QuickBuildComplete", true);
		self->SetVar(u"NumWarnings", 0);
		self->AddToGroup("reset");
	}

}

void ActMine::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	auto* detroyable = self->GetComponent<DestroyableComponent>();
	if (!detroyable) return;
	if (status == "ENTER" && self->GetVar<bool>(u"QuickBuildComplete") == true && detroyable->IsEnemy(entering)) {
		GameMessages::PlayFXEffect(self->GetObjectID(), 242, u"orange", "sirenlight_B").Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->AddTimer("Tick", TICK_TIME);
	}
}

void ActMine::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "Tick") {
		if (self->GetVar<int>(u"NumWarnings") >= MAX_WARNINGS) {
			auto* skill = self->GetComponent<SkillComponent>();
			if (!skill) return;
			skill->CalculateBehavior(SKILL_ID, BEHAVIOR_ID, LWOOBJID_EMPTY);
			self->AddTimer("BlowedUp", BLOWED_UP_TIME);
		} else {
			GameMessages::PlayFXEffect(self->GetObjectID(), 242, u"orange", "sirenlight_B").Send(UNASSIGNED_SYSTEM_ADDRESS);
			self->AddTimer("Tick", TICK_TIME);
			self->SetVar(u"NumWarnings", self->GetVar<int>(u"NumWarnings") + 1);
		}
	}

	if (timerName == "BlowedUp") {
		self->Kill(self);
	}
}
