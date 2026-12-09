/*
 * Darkflame Universe
 * Copyright 2018
 */

#ifndef BUILDBORDERCOMPONENT_H
#define BUILDBORDERCOMPONENT_H

#include "BitStream.h"
#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

#include <set>

namespace GameMessages {
	struct DoneArrangingWithItem;
}

 /**
  * Component for the build border, allowing the user to start building when interacting with it
  */
class BuildBorderComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::BUILD_BORDER;

	BuildBorderComponent(Entity* parent, const int32_t componentID);
	~BuildBorderComponent() override;

	/**
	 * Causes the originator to start build with this entity as a reference point
	 * @param originator the entity (probably a player) that triggered the event
	 */
	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	// The player is done arranging at this border (DoneArrangingWithItem): what they built with goes back to their
	// models. Only a player that used the border is answered when they pick something new.
	bool MsgDoneArrangingWithItem(GameMessages::NetGameMsgEvent<GameMessages::DoneArrangingWithItem>& event);

	// Whether this border started a build for the player and they have not left it since
	bool HasUser(const Entity& player) const { return m_Users.contains(player.GetObjectID()); }
	void AddUser(const Entity& player) { m_Users.insert(player.GetObjectID()); }
	void RemoveUser(const Entity& player) { m_Users.erase(player.GetObjectID()); }

	// The player left the world (disconnected or changed zone): none of the borders keeps a build session of theirs
	static void OnPlayerRemoved(const Entity& player);

private:
	std::set<LWOOBJID> m_Users;
};

#endif // BUILDBORDERCOMPONENT_H
