#include "DoorIndicatorServer.h"
#include "GeneralUtils.h"
#include "Entity.h"

void DoorIndicatorServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&DoorIndicatorServer::OnFireEventServerSide>();
}

void DoorIndicatorServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	const bool deactivated = self->HasVar(u"name_deactivated_event") && args == self->GetVarAsString(u"name_deactivated_event");
	const bool activated = self->HasVar(u"name_activated_event") && args == self->GetVarAsString(u"name_activated_event");
	if (deactivated || activated) self->SetNetworkVar<bool>(u"FlameOn", true);
}
