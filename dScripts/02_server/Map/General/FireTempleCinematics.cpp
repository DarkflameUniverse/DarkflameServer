#include "FireTempleCinematics.h"
#include "Entity.h"
#include "EntityManager.h"
#include "EffectsMessages.h"
#include "PhantomPhysicsComponent.h"
#include "dpEntity.h"
#include "dZoneManager.h"
#include "Zone.h"

std::optional<float> FireTempleCinematics::GetCinematicInfo(const std::string& pathName) {
	const auto* const zone = Game::zoneManager->GetZone();
	const auto* const path = zone ? zone->GetPath(pathName) : nullptr;
	if (!path) return std::nullopt;
	float time = 0.0f;
	for (size_t i = 0; i + 1 < path->pathWaypoints.size(); i++) time += path->pathWaypoints[i].camera.time;
	return time;
}

std::vector<Entity*> FireTempleCinematics::ObjectsInVolume(Entity* volume) {
	std::vector<Entity*> objects;
	auto* const phantom = volume ? volume->GetComponent<PhantomPhysicsComponent>() : nullptr;
	if (!phantom || !phantom->GetdpEntity()) return objects;
	for (const auto id : phantom->GetdpEntity()->GetCurrentlyCollidingObjects()) {
		if (auto* const object = Game::entityManager->GetEntity(id)) objects.push_back(object);
	}
	return objects;
}

void FireTempleCinematics::PlayCinematic(Entity* player, const std::u16string& pathName) {
	if (!player || !player->IsPlayer()) return;
	GameMessages::PlayCinematic cinematic;
	cinematic.target = player->GetObjectID();
	cinematic.pathName = pathName;
	cinematic.Send(player->GetSystemAddress());
}
