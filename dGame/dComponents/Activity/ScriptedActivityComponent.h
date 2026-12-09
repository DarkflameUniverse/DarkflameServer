#ifndef __SCRIPTEDACTIVITYCOMPONENT__H__
#define __SCRIPTEDACTIVITYCOMPONENT__H__

#include "ActivityComponent.h"
#include "eReplicaComponentType.h"

class Entity;

namespace GameMessages {
	struct MessageBoxRespond;
}

class ScriptedActivityComponent final : public ActivityComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SCRIPTED_ACTIVITY;
	ScriptedActivityComponent(Entity* parent, const int32_t componentID);

	// The player's answer to a message box of this activity (its lobby's exit and play buttons): for the player that
	// answered, not for an answer to another player's box.
	bool MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event);
};

#endif  //!__SCRIPTEDACTIVITYCOMPONENT__H__
