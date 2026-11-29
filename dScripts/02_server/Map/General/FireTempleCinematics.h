#pragma once
#include <string>
#include <optional>

class Entity;

// Shared by the Fire Temple room managers (L_WAVES_MANAGER_SERVER, L_BOSS_MANAGER_SERVER)
namespace FireTempleCinematics {
	// LEVEL:GetCinematicInfo(path): the camera path's time (its waypoints' times but the last one's), nothing without
	// the path
	std::optional<float> GetCinematicInfo(const std::string& pathName);
	// Every object in the phantom volumes of the group, the Lua's GetObjectsInPhysicsBounds
	std::vector<Entity*> ObjectsInVolume(Entity* volume);
	// PlayCinematic{ pathName, rerouteID = player } to a player
	void PlayCinematic(Entity* player, const std::u16string& pathName);
}
