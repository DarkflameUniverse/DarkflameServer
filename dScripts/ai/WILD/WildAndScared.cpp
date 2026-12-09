#include "WildAndScared.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void WildAndScared::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WildAndScared::OnUse>();
}

void WildAndScared::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	GameMessages::PlayAnimation(self->GetObjectID(), u"scared").Send(UNASSIGNED_SYSTEM_ADDRESS);
}
