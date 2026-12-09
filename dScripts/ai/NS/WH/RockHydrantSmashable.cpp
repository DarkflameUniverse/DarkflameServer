#include "RockHydrantSmashable.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "GeneralUtils.h"

void RockHydrantSmashable::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RockHydrantSmashable::OnDie>();
}

void RockHydrantSmashable::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	const auto hydrantName = self->GetVar<std::u16string>(u"hydrant");

	EntityInfo info{};
	info.lot = ROCK_HYDRANT_BROKEN;
	info.pos = self->GetPosition();
	info.rot = self->GetRotation();
	info.settings.Insert<std::string>(u"hydrant", GeneralUtils::UTF16ToWTF8(hydrantName));
	info.spawnerID = self->GetSpawnerID();

	auto* hydrant = Game::entityManager->CreateEntity(info);

	Game::entityManager->ConstructEntity(hydrant);
}
