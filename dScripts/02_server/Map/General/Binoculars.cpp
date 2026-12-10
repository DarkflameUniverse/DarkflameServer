#include "Binoculars.h"
#include "FlagComponent.h"
#include "GeneralUtils.h"
#include "Character.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "Game.h"
#include "dServer.h"

void Binoculars::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&Binoculars::OnUse>();
}

void Binoculars::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	const auto number = self->GetVarAsString(u"number");

	const int32_t flag = GeneralUtils::TryParse(std::to_string(Game::server->GetZoneID()).substr(0, 2) + number, 0);
	GameMessages::GetFlag flagMsg;
	flagMsg.target = user->GetObjectID();
	flagMsg.flagID = flag;
	flagMsg.Send();
	if (!flagMsg.flag) {
		auto* const flagComponent = user->GetComponent<FlagComponent>();
		if (flagComponent) flagComponent->SetFlag(flag, true);
		GameMessages::FireEventClientSide(self->GetObjectID(), u"achieve", LWOOBJID_EMPTY, LWOOBJID_EMPTY).SendToClient(user->GetSystemAddress());
	}
}
