#include "DoorIndicatorServer.h"
#include "Entity.h"

void DoorIndicatorServer::OnFireEventServerSide(Entity* self, Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3) {
	const bool deactivated = self->HasVar(u"name_deactivated_event") && args == self->GetVarAsString(u"name_deactivated_event");
	const bool activated = self->HasVar(u"name_activated_event") && args == self->GetVarAsString(u"name_activated_event");
	if (deactivated || activated) self->SetNetworkVar<bool>(u"FlameOn", true);
}
