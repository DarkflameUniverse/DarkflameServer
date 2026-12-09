#include "WildNinjaBricks.h"
#include "GeneralUtils.h"
#include "Entity.h"
#include "EffectsMessages.h"

void WildNinjaBricks::OnStartup(Entity* self) {
	self->AddToGroup("Ninjastuff");
}

void WildNinjaBricks::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WildNinjaBricks::OnNotifyObject>();
}

void WildNinjaBricks::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	if (name == "Crane") GameMessages::PlayAnimation(self->GetObjectID(), u"crane").Send(UNASSIGNED_SYSTEM_ADDRESS);
	else if (name == "Tiger") GameMessages::PlayAnimation(self->GetObjectID(), u"tiger").Send(UNASSIGNED_SYSTEM_ADDRESS);
	else if (name == "Mantis") GameMessages::PlayAnimation(self->GetObjectID(), u"mantis").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

