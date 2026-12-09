#include "SimpleOnceOnlyMoverSpinnerEvent.h"
#include "GeneralUtils.h"

#include "Entity.h"
#include "MovingPlatformComponent.h"

void SimpleOnceOnlyMoverSpinnerEvent::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&SimpleOnceOnlyMoverSpinnerEvent::OnFireEventServerSide>();
}

void SimpleOnceOnlyMoverSpinnerEvent::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& msg) {
	[[maybe_unused]] Entity* sender = msg.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(msg.msg.args);
	[[maybe_unused]] int32_t param1 = msg.msg.param1;
	[[maybe_unused]] int32_t param2 = msg.msg.param2;
	[[maybe_unused]] int32_t param3 = msg.msg.param3;
	const auto event = self->GetVarAsString(u"name_deactivated_event");
	if (event.empty() || args != event) return;
	if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->GotoWaypoint(1);
}
