#include "HydrantSmashable.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "GeneralUtils.h"

void HydrantSmashable::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&HydrantSmashable::OnDie>();
}

void HydrantSmashable::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	const auto hydrantName = self->GetVar<std::u16string>(u"hydrant");

	EntityInfo info{};
	info.lot = HYDRANT_BROKEN;
	info.pos = self->GetPosition();
	info.rot = self->GetRotation();
	info.settings.Insert<std::string>(u"hydrant", GeneralUtils::UTF16ToWTF8(hydrantName));
	info.spawnerID = self->GetSpawnerID();

	auto* hydrant = Game::entityManager->CreateEntity(info);

	Game::entityManager->ConstructEntity(hydrant);
}
