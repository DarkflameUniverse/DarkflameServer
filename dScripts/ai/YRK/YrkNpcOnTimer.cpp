#include "YrkNpcOnTimer.h"

#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "GameMessages.h"
#include "MovementAIComponent.h"
#include "RenderComponent.h"
#include "ZoneFile.h"

#include <algorithm>

namespace {
	const std::u16string STATE = u"yrkState";
	const std::u16string RUNNING = u"bRunning";
	const std::u16string EVENT_NUM = u"WPEvent_NUM";
	// The waypoint whose actions WayPointEvent runs (the Lua keeps their names and values: they are that waypoint's)
	const std::u16string EVENT_WAYPOINT = u"yrkEventWaypoint";

	constexpr float IDLE_SPEED = 0.75f;
	constexpr float RUN_SPEED = 5.0f;
	constexpr float WAVE_RADIUS = 20.0f;
	const std::string WAVE_RADIUS_NAME = "WaveRadius";
	constexpr int32_t PLAYER_FACTION = 1;
}

YrkNpcOnTimer::State YrkNpcOnTimer::GetState(const Entity* self) {
	return static_cast<State>(self->GetVar<int32_t>(STATE));
}

void YrkNpcOnTimer::OnStartup(Entity* self) {
	self->SetVar<bool>(RUNNING, false);
	// UseWayPoints: the script runs the waypoint actions and sends ContinueWaypoints itself. FollowWaypoints: the
	// movement AI already walks the attached path it loaded.
	auto* const movement = self->GetComponent<MovementAIComponent>();
	if (movement) movement->SetScriptRunsWaypointActions(true);
	self->SetProximityRadius(WAVE_RADIUS, WAVE_RADIUS_NAME);
	self->SetVar<int32_t>(EVENT_NUM, 1);
	// beginStateMachine("idle")
	SetState(self, State::Idle);
	// registerWithZoneControlObject: ObjectLoaded to the zone control, which no zone with these NPCs listens to
}

void YrkNpcOnTimer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&YrkNpcOnTimer::OnTimerDone>();
	registrar.Register<&YrkNpcOnTimer::OnProximityUpdate>();
	registrar.Register<&YrkNpcOnTimer::OnNotifyObject>();
}

void YrkNpcOnTimer::SetState(Entity* self, const State state) {
	// setState runs the new state's onEnter even when it is the state it is in (WayPointEvent runs its next action so)
	self->SetVar<int32_t>(STATE, static_cast<int32_t>(state));
	switch (state) {
	case State::Idle: SetPathingSpeed(self, IDLE_SPEED); break;
	case State::Run: SetPathingSpeed(self, RUN_SPEED); break;
	case State::WayPointEvent: WayPointEventEnter(self); break;
	}
}

void YrkNpcOnTimer::OnWaypointReached(Entity* self, const uint32_t waypointIndex) {
	// run.onArrived
	if (GetState(self) == State::Run) {
		ContinueWaypoints(self);
		SetPathingSpeed(self, RUN_SPEED);
		return;
	}

	// The global onArrived, for the states without their own
	const auto* const movement = self->GetComponent<MovementAIComponent>();
	const auto* const path = movement ? movement->GetPath() : nullptr;
	if (path && waypointIndex < path->pathWaypoints.size() && !path->pathWaypoints[waypointIndex].actions.empty()) {
		self->SetVar<uint32_t>(EVENT_WAYPOINT, waypointIndex);
		SetState(self, State::WayPointEvent);
	} else {
		ContinueWaypoints(self);
	}
}

void YrkNpcOnTimer::WayPointEventEnter(Entity* self) {
	const auto* const movement = self->GetComponent<MovementAIComponent>();
	const auto* const path = movement ? movement->GetPath() : nullptr;
	const auto waypoint = self->GetVar<uint32_t>(EVENT_WAYPOINT);
	const auto number = self->GetVar<int32_t>(EVENT_NUM);
	if (path && waypoint < path->pathWaypoints.size() && number >= 1 && number <= static_cast<int32_t>(path->pathWaypoints[waypoint].actions.size())) {
		// Copied: an action may change the path
		const auto [name, value] = path->pathWaypoints[waypoint].actions[number - 1];
		WayPointEventFunc(self, name, value);
	} else {
		self->SetVar<int32_t>(EVENT_NUM, 1);
		ContinueWaypoints(self);
	}
}

void YrkNpcOnTimer::WayPointEventFunc(Entity* self, const std::string& name, const std::string& value) {
	if (name == "delay") {
		GameMessages::StopMoving stop;
		stop.target = self->GetObjectID();
		self->HandleMsg(stop);
		self->AddTimer("DelayAction", GeneralUtils::TryParse<float>(value).value_or(0.0f));
	}
	if (name == "emote") {
		RenderComponent::PlayAnimation(self, value);
		const auto time = RenderComponent::GetAnimationTime(self, value);
		self->AddTimer("DelayActionEmote", std::max(time, 1.0f));
	}
	if (name == "pathspeed") {
		SetPathingSpeed(self, GeneralUtils::TryParse<float>(value).value_or(0.0f));
		self->SetVar<int32_t>(EVENT_NUM, self->GetVar<int32_t>(EVENT_NUM) + 1);
		SetState(self, State::WayPointEvent);
	}
	// Any other action does nothing, and nothing moves it on from that waypoint
}

void YrkNpcOnTimer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	if (msg.name != "DelayAction" && msg.name != "DelayActionEmote") return;
	self->SetVar<int32_t>(EVENT_NUM, self->GetVar<int32_t>(EVENT_NUM) + 1);
	if (!self->GetVar<bool>(RUNNING)) {
		SetState(self, State::WayPointEvent);
	} else if (msg.name == "DelayAction") {
		SetState(self, State::Run);
		ContinueWaypoints(self);
	} else {
		ContinueWaypoints(self);
		SetState(self, State::Run);
	}
}

void YrkNpcOnTimer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	// idle.onProximityUpdate, which WayPointEvent hands on to; run has none
	if (GetState(self) == State::Run) return;
	if (msg.status != "ENTER" || msg.name != WAVE_RADIUS_NAME || !msg.other) return;
	// GetFaction().faction: its first faction
	const auto* const destroyable = msg.other->GetComponent<DestroyableComponent>();
	if (!destroyable || destroyable->GetFactionIDs().empty() || destroyable->GetFactionIDs().front() != PLAYER_FACTION) return;
	GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"emote", "").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void YrkNpcOnTimer::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	const auto name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	if (name == "npc_panic") {
		self->SetVar<bool>(RUNNING, true);
		SetState(self, State::Run);
	} else if (name == "npc_idle") {
		self->SetVar<bool>(RUNNING, false);
		SetState(self, State::Idle);
	}
}

void YrkNpcOnTimer::SetPathingSpeed(Entity* self, const float speed) {
	GameMessages::SetPathingSpeed msg;
	msg.target = self->GetObjectID();
	msg.speed = speed;
	self->HandleMsg(msg);
}

void YrkNpcOnTimer::ContinueWaypoints(Entity* self) {
	GameMessages::ContinueWaypoints msg;
	msg.target = self->GetObjectID();
	self->HandleMsg(msg);
}
