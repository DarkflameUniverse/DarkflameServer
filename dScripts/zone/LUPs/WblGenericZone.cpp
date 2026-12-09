#include "WblGenericZone.h"
#include "GeneralUtils.h"
#include "CharacterComponent.h"

void WblGenericZone::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WblGenericZone::OnFireEventServerSide>();
}

void WblGenericZone::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == m_WblAbortMsg) {
		if (!sender) return;

		auto* characterComponent = sender->GetComponent<CharacterComponent>();
		if (characterComponent) characterComponent->SendToZone(m_WblMainZone);
	}
}
