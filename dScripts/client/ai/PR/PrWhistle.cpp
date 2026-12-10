#include "PrWhistle.h"
#include "CharacterComponent.h"
#include "GeneralUtils.h"
#include "Character.h"
#include "Entity.h"

void PrWhistle::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PrWhistle::OnFireEventServerSide>();
}

void PrWhistle::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "unlockEmote") {
		auto* const characterComponent = sender->GetComponent<CharacterComponent>();

		if (characterComponent != nullptr) {
			characterComponent->UnlockEmote(115);
		}
	}
}
