#include "EventCounterUtil.h"
#include "GeneralUtils.h"
#include "Entity.h"
#include "EntityManager.h"

namespace {
	constexpr int32_t DefaultCounterMin = 0;
	constexpr int32_t DefaultCounterMax = 1;

	void SendEvent(Entity* self, const bool upperLimitReached) {
		const std::u16string eventVar = upperLimitReached ? u"maxHit_event" : u"minHit_event";
		const std::u16string groupVar = upperLimitReached ? u"maxHit_group" : u"minHit_group";
		if (!self->HasVar(eventVar) || !self->HasVar(groupVar)) return;
		const auto eventName = self->GetVarAsString(eventVar);
		for (auto* const obj : Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(groupVar))) {
			if (obj) obj->OnFireEventServerSide(self, eventName);
		}
	}
}

void EventCounterUtil::OnStartup(Entity* self) {
	self->SetVar<int32_t>(u"max", self->HasVar(u"max") ? self->GetVarAs<int32_t>(u"max") : DefaultCounterMax);
	const auto cntMin = self->HasVar(u"min") ? self->GetVarAs<int32_t>(u"min") : DefaultCounterMin;
	self->SetVar<int32_t>(u"min", cntMin);
	self->SetVar<int32_t>(u"counter", cntMin);
}

void EventCounterUtil::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&EventCounterUtil::OnFireEventServerSide>();
}

void EventCounterUtil::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	auto counter = self->GetVar<int32_t>(u"counter");
	const auto cntMax = self->GetVar<int32_t>(u"max");
	const auto name = GeneralUtils::ASCIIToUTF16(args);
	if (!self->HasVar(name)) return;
	const auto eventType = self->GetVarAsString(name);
	if (eventType == "increment") {
		counter++;
		if (counter == cntMax) SendEvent(self, true);
		else if (counter > cntMax) return;
		self->SetVar<int32_t>(u"counter", counter);
	} else if (eventType == "decrement") {
		counter--;
		const auto cntMin = self->GetVar<int32_t>(u"min");
		if (counter == cntMin) SendEvent(self, false);
		else if (counter < cntMin) return;
		self->SetVar<int32_t>(u"counter", counter);
	}
}
