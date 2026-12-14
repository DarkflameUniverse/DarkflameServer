#ifndef __TRIGGERCOMPONENT__H__
#define __TRIGGERCOMPONENT__H__

#include "Component.h"
#include "LUTriggers.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct ZoneSummaryDismissed;
	struct CollisionPhantom;
	struct OffCollisionPhantom;
	struct TimerDone;
	struct RequestUseEvent;
	struct FireEventServerSide;
	struct ToggleTrigger;
}

class TriggerComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::TRIGGER;

	explicit TriggerComponent(Entity* parent, const int32_t componentID, const std::string triggerInfo);

	void TriggerEvent(eTriggerEventType event, Entity* optionalTarget = nullptr);
	LUTriggers::Trigger* GetTrigger() const { return m_Trigger; }
	void SetTriggerEnabled(bool enabled){ m_Trigger->enabled = enabled; };

	// The client's Startup: the trigger's events come from the messages the object hears
	void Startup() override;

	// A thing entered or left the object's volume (ENTER, EXIT)
	bool MsgCollisionPhantom(GameMessages::CollisionPhantom& msg);
	bool MsgOffCollisionPhantom(GameMessages::OffCollisionPhantom& msg);
	// One of the object's timers ended (TIMER_DONE)
	bool MsgTimerDone(GameMessages::TimerDone& msg);
	// The object was used (INTERACT); not the mission choice of a multi-interact use
	bool MsgRequestUse(GameMessages::RequestUseEvent& event);
	// The server fired an event at the object (CUSTOM_EVENT); a client's does not set a trigger off
	bool MsgFireEventServerSide(GameMessages::NetGameMsgEvent<GameMessages::FireEventServerSide>& event);

	// The zone summary was dismissed (it names no player in every live message; one it names must be the player that sent it)
	bool MsgZoneSummaryDismissed(GameMessages::NetGameMsgEvent<GameMessages::ZoneSummaryDismissed>& event);
	bool MsgToggleTrigger(GameMessages::ToggleTrigger& msg);


private:

	void HandleTriggerCommand(LUTriggers::Command* command, Entity* optionalTarget);
	std::vector<Entity*> GatherTargets(LUTriggers::Command* command, Entity* optionalTarget);

	// Trigger Event Handlers
	void HandleFireEvent(Entity* targetEntity, std::string args);
	void HandleDestroyObject(Entity* targetEntity, std::string args);
	void HandleToggleTrigger(Entity* targetEntity, std::string args);
	void HandleResetRebuild(Entity* targetEntity, std::string args);
	void HandleMoveObject(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleRotateObject(Entity* targetEntity, std::vector<std::string> argArray);
	void HandlePushObject(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleRepelObject(Entity* targetEntity, std::string args);
	void HandleSetTimer(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleCancelTimer(Entity* targetEntity, std::string args);
	void HandlePlayCinematic(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleToggleBBB(Entity* targetEntity, std::string args);
	void HandleUpdateMission(Entity* targetEntity, std::vector<std::string> argArray);
	void HandlePlayEffect(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleCastSkill(Entity* targetEntity, std::string args);
	void HandleSetPhysicsVolumeEffect(Entity* targetEntity, std::vector<std::string> argArray);
	void HandleSetPhysicsVolumeStatus(Entity* targetEntity, std::string args);
	void HandleActivateSpawnerNetwork(std::string args);
	void HandleDeactivateSpawnerNetwork(std::string args);
	void HandleResetSpawnerNetwork(std::string args);
	void HandleDestroySpawnerNetworkObjects(std::string args);
	void HandleActivatePhysics(Entity* targetEntity, std::string args);
	void HandleTurnAroundOnPath(Entity* targetEntity);
	void HandleGoForwardOnPath(Entity* targetEntity);
	void HandleGoBackwardOnPath(Entity* targetEntity);
	void HandleStopPathing(Entity* targetEntity);
	void HandleStartPathing(Entity* targetEntity);
	void HandleGoToWaypoint(Entity* targetEntity, const std::vector<std::string>& argArray);
	void HandleSetPath(Entity* targetEntity, std::vector<std::string> argArray);

	LUTriggers::Trigger* m_Trigger;
};
#endif  //!__TRIGGERCOMPONENT__H__
