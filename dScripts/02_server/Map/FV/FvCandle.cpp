#include "FvCandle.h"
#include "MissionComponent.h"
#include "RenderComponent.h"
#include "eReplicaComponentType.h"

std::vector<int32_t> FvCandle::m_Missions = { 850, 1431, 1529, 1566, 1603 };

void FvCandle::OnStartup(Entity* self) {
	auto* render = static_cast<RenderComponent*>(self->GetComponent(eReplicaComponentType::RENDER));
	if (render == nullptr)
		return;

	render->PlayEffect(2108, u"create", "candle_light", LWOOBJID_EMPTY, 1.0f, 1.0f, true);
	self->SetI32(u"Smoke", static_cast<int32_t>(5));
	self->SetBoolean(u"AmHit", false);
}

void FvCandle::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvCandle::OnHit>();
	registrar.Register<&FvCandle::OnSkillEventFired>();
	registrar.Register<&FvCandle::OnTimerDone>();
}

void FvCandle::OnHit(Entity* self, GameMessages::OnHit& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	BlowOutCandle(self, attacker);
}

// The water gun blows candles out too
void FvCandle::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* caster = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (message == "waterspray" && caster) BlowOutCandle(self, caster);
}

void FvCandle::BlowOutCandle(Entity* self, Entity* blower) {
	if (self->GetBoolean(u"AmHit"))
		return;

	auto* render = static_cast<RenderComponent*>(self->GetComponent(eReplicaComponentType::RENDER));
	if (render == nullptr)
		return;

	auto* missionComponent = blower->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		for (const auto mission : m_Missions) {
			missionComponent->ForceProgressTaskType(mission, 1, 1);
		}
	}

	//Update mission tasks here
	self->SetBoolean(u"AmHit", true);

	render->StopEffect("candle_light", false);
	render->PlayEffect(2109, u"create", "candle_smoke", LWOOBJID_EMPTY, 1.0f, 1.0f, true);

	self->AddTimer("SmokeTime", self->GetI32(u"Smoke"));
}

void FvCandle::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	self->SetBoolean(u"AmHit", false);

	auto* render = static_cast<RenderComponent*>(self->GetComponent(eReplicaComponentType::RENDER));
	if (render == nullptr)
		return;

	render->StopEffect("candle_smoke", false);
	render->PlayEffect(2108, u"create", "candle_light", LWOOBJID_EMPTY, 1.0f, 1.0f, true);
}
