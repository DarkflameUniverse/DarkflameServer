#include "BurningTile.h"
#include "GeneralUtils.h"
#include "SkillComponent.h"

void BurningTile::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&BurningTile::OnFireEventServerSide>();
}

void BurningTile::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "PlayerEntered") {
		auto* skillComponent = sender->GetComponent<SkillComponent>();

		if (skillComponent == nullptr) {
			return;
		}

		skillComponent->CalculateBehavior(726, 11723, sender->GetObjectID(), true);
	}
}
