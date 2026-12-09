#include "PropertyDeathPlane.h"
#include "Entity.h"
#include "GameMessages.h"
#include "MovementMessages.h"
#include "EntityManager.h"

void PropertyDeathPlane::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PropertyDeathPlane::OnCollisionPhantom>();
}

void PropertyDeathPlane::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	const auto teleportGroup = Game::entityManager->GetEntitiesInGroup("Teleport");

	if (teleportGroup.size() == 0) {
		return;
	}

	auto* teleport = teleportGroup[0];

	GameMessages::Teleport(target->GetObjectID(), teleport->GetPosition(), teleport->GetRotation()).SendToClient(target->GetSystemAddress());
}
