#ifndef __PLAYERMANAGER__H__
#define __PLAYERMANAGER__H__

#include "dCommonVars.h"

#include <string>

class Entity;
struct SystemAddress;

namespace PlayerManager {
	void AddPlayer(Entity* player);

	bool RemovePlayer(Entity* player);

	Entity* GetPlayer(const SystemAddress& sysAddr);

	Entity* GetPlayer(const std::string& name);

	Entity* GetPlayer(LWOOBJID playerID);

	const std::vector<Entity*>& GetAllPlayers();

	// A player leaving this world (a disconnect or a zone change): what they were doing here ends, they are saved when
	// `save` (a player sent to another instance was saved when they were sent), and their object is destroyed
	void LeaveWorld(Entity& player, bool save);
};

#endif  //!__PLAYERMANAGER__H__
