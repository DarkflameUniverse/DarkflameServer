/*
 * Darkflame Universe
 * Copyright 2018
 */

#ifndef SCRIPTCOMPONENT_H
#define SCRIPTCOMPONENT_H

#include "CppScripts.h"
#include "Component.h"
#include "GameMessages.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>
#include <string>
#include "eReplicaComponentType.h"

struct ObjectLoadState;

namespace GameMessages {
	struct UseStateMachine;
	struct AddState;
	struct AddSubState;
	struct AddMessage;
	struct SetState;
	struct SetSubState;
	struct UseStateLogger;
	struct RequestActivityExit;
	struct MessageBoxRespond;
	struct ChoiceBoxRespond;
	struct ZonePropertyModelEquipped;
	struct ZonePropertyModelRotated;
	struct ActivityStateChangeRequest;
	struct CinematicUpdate;
	struct EmoteReceived;
	struct TimerDone;
	struct ProximityUpdate;
	struct CollisionPhantom;
	struct OffCollisionPhantom;
	struct OnHit;
	struct HitOrHealResult;
	struct PlayerDied;
	struct PlayerExit;
	struct RebuildStart;
	struct ZonePropertyModelPlaced;
	struct ZonePropertyModelPickedUp;
	struct ZonePropertyModelRemoved;
	struct ZonePropertyModelRemovedWhileEquipped;
	struct ArrivedAtDesiredWaypoint;
	struct PlatformAtLastWaypoint;
	struct Departed;
	struct SkillEventFired;
	struct CastSkill;
	struct Die;
	struct NotifyObject;
	struct RebuildNotifyState;
	struct NotifyPetTamingMinigame;
	struct ZoneLoadedInfo;
	struct ActivityNotify;
	struct ChildLoaded;
	struct ChildRemoved;
	struct RequestUseEvent;
	struct FireEventServerSide;
	struct MissionDialogueOK;
	struct RespondToMission;
	struct PlayerLoaded;
	struct PlayerRailArrivedNotification;
	struct ShootingGalleryFire;
}

class Entity;

/**
 * Handles the loading and execution of server side scripts on entities, scripts were originally written in Lua,
 * here they're written in C++
 */
class ScriptComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SCRIPT;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	ScriptComponent(Entity* parent, const int32_t componentID, const std::string& scriptName, bool serialized, bool client = false);

	// One the object's registry or level config gives (LWOScriptComponent's allocator): its script comes from the
	// ScriptComponent row and custom_script_server / custom_script_client
	ScriptComponent(Entity* parent, const int32_t componentID);

	void LoadDataFromTemplate() override;
	void LoadConfigData() override;

	// The client's script component Startup: registers every message the script handles on the object, at this
	// component's place among the object's components
	void Startup() override;

	/**
	 * Gives a message to this object's script: the script's handler for it. Returns whether the script handled it.
	 *
	 * Used by the handlers that own a client's message (validating it first) and by the object's own handlers for
	 * messages its script hears of (the forwarders RegisterScriptMessages adds). Everything else sends the message to
	 * the object with HandleMsg.
	 */
	template<typename Msg>
	bool CallScript(Msg& msg) {
		if (!m_Script) return false;
		if (const auto thunk = FindHandler(msg.msgId)) return thunk(*m_Script, *m_Parent, msg);
		return false;
	}

	// CallScript on entity's script component, if it has one
	template<typename Msg>
	static bool Forward(Entity& entity, Msg& msg) {
		auto* const scriptComponent = Of(entity);
		return scriptComponent && scriptComponent->CallScript(msg);
	}

	// The entity's script component (nullptr when it has none)
	static ScriptComponent* Of(Entity& entity);

	// Whether the script registered a handler for a message (tests, reports)
	bool HandlesMessage(const MessageType::Game msgId) const { return FindHandler(msgId) != nullptr; }

	// Messages a script hears of only through the handler that owns the client's message (which validates it) or
	// through the object's own handler for it, never through a forwarder of the script component
	static bool IsOwnerForwarded(const MessageType::Game msgId);

	// The server script an object runs, as the client picks its script: a non-empty custom script (the level config's
	// custom_script_server) always wins over the ScriptComponent row's; an empty or missing one leaves the row's
	static const std::string& ChooseServerScript(const std::string& rowScript, const std::string& customScript);

	// True the first time a custom script with no C++ port replaces a row script on this LOT (logged once per LOT)
	static bool FirstUnportedReplacement(const LOT lot);

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Returns the script that's attached to this entity
	 * @return the script that's attached to this entity
	 */
	CppScripts::Script* const GetScript();

	/**
	 * Sets whether the component is serialized (false: a server-only script the client has no component for)
	 * @param var whether the entity should be serialized
	 */
	void SetSerialized(const bool var) { m_Serialized = var; }

	/**
	 * Sets the script using a path by looking through dScripts for a script that matches
	 * @param scriptName the name of the script to find
	 */
	void SetScript(const std::string& scriptName);

	/**
	 * Sets the script itself (it is not owned: scripts are shared singletons)
	 */
	void SetScript(CppScripts::Script* const script);

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// The player asked to leave the activity this object's script runs (a cancel only): the player named must be the
	// player that sent it. The script hears of it as OnRequestActivityExit.
	bool MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event);

	// The player's answer to a message box or a choice box of this object: the script hears of it with the player that
	// answered (not for an answer to another player's box). A server send names that player as sender (the answers the
	// shooting galleries' scripts hear).
	bool MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event);
	bool MsgChoiceBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::ChoiceBoxRespond>& event);

	// A player's activity state change (OnActivityStateChangeRequest): a client's only for its own player; the player's
	// CharacterComponent passes it on to the shooting galleries first (a server send).
	bool MsgActivityStateChangeRequest(GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest>& event);

	// A player's cinematic moved on (OnCinematicUpdate with the player as sender): only as the player's
	// CharacterComponent passes it on to every scripted object (a server send naming the player as sender).
	bool MsgCinematicUpdate(GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate>& event);

	// An emote played at this object (OnEmoteReceived with the object that played it)
	bool MsgEmoteReceived(GameMessages::EmoteReceived& msg);

	// The script's state machine (state.lua). Once it exists, the script's messages go to the current sub-state's
	// table, then the current state's, then the global function, the first that has it.
	struct StateMachine {
		struct State {
			std::string name;
			std::string functionName;
			std::vector<std::pair<std::string, std::string>> subStates; // name, functionName
		};
		std::vector<State> states;
		int32_t lastAdded{ -1 };
		int32_t current{ -1 }; // AddState points it at the state it adds, without entering it
		int32_t currentSub{ -1 };
		bool entered{}; // a SetState has entered a state
		bool begun{}; // AddMessage was sent
		bool logging{};
		std::vector<std::string> messages; // the names AddMessage registered
	};

	// The script asks for its state machine: made once, a second ask only logs
	bool MsgUseStateMachine(GameMessages::UseStateMachine& msg);
	bool UsesStateMachine() const { return m_StateMachine != nullptr; }
	const StateMachine* GetStateMachine() const { return m_StateMachine.get(); }
	bool MsgAddState(GameMessages::AddState& msg);
	bool MsgAddSubState(GameMessages::AddSubState& msg);
	bool MsgAddMessage(GameMessages::AddMessage& msg);
	bool MsgSetState(GameMessages::SetState& msg);
	bool MsgSetSubState(GameMessages::SetSubState& msg);
	bool MsgUseStateLogger(GameMessages::UseStateLogger& msg);

	// Where a script message goes: the table of the current sub-state, then of the state (empty when there is none);
	// nullopt when the machine refuses it (not begun, or no state yet)
	std::optional<std::pair<std::string, std::string>> StateTables() const;

	// A builder equipped or rotated a model on the property: the zone control's script hears of it
	// (OnZonePropertyModelEquipped, OnZonePropertyModelRotated with the player). A client's message must go to the zone
	// control and name the player that sent it, and that player must be able to build on the property.
	bool MsgZonePropertyModelEquipped(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelEquipped>& event);
	bool MsgZonePropertyModelRotated(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelRotated>& event);

	// Registers a message from a script to be listened for on the parent object
	template<typename ScriptClass, typename DerivedMsgType>
	void RegisterMsg(ScriptClass* scriptThis, bool (ScriptClass::*scriptHandler)(Entity&, DerivedMsgType&)) {
		static_assert(std::is_base_of_v<GameMessages::GameMsg, DerivedMsgType>, "DerivedMsgType must derive from GameMessages::GameMsg base class.");
		const auto boundMsg = std::bind(scriptHandler, scriptThis, std::placeholders::_1, std::placeholders::_2);
		auto* const parent = m_Parent;
		const auto castWrapper = [parent, boundMsg](GameMessages::GameMsg& msg) {
			return boundMsg(*parent, static_cast<DerivedMsgType&>(msg));
			};
		DerivedMsgType msg;
		m_Parent->RegisterMsg(msg.msgId, castWrapper);
	}

private:
	CppScripts::ScriptRegistrar::Thunk FindHandler(const MessageType::Game msgId) const {
		for (const auto& entry : m_Handlers) if (entry.msgId == msgId) return entry.thunk;
		return nullptr;
	}

	// Asks the script for its messages and registers a forwarder on the object for each one it hears of through the
	// script component (once per message: the forwarder calls whatever script is set when the message comes)
	void RegisterScriptMessages();
	void AddForwarder(const MessageType::Game msgId);
	// A use of the object: the script hears of it before the components, but not of the mission choice of a
	// multi-interact use
	void AddUseForwarder();

	// The script's handlers (declared in RegisterMessages)
	std::vector<CppScripts::ScriptRegistrar::Entry> m_Handlers;
	// The messages this component registered a forwarder for on the object
	std::vector<MessageType::Game> m_ForwardedIds;
	bool m_Started = false;
	std::unique_ptr<StateMachine> m_StateMachine;

	/**
	 * The script attached to this entity
	 */
	CppScripts::Script* m_Script;

	/**
	 * Whether the component is serialized (false: a server-only script the client has no component for)
	 */
	bool m_Serialized;

	/**
	 * Whether or not this script is a client script
	 */
	bool m_Client;

	std::string m_ScriptName;

	// Made from the registry / level config: LoadDataFromTemplate and LoadConfigData pick the script
	bool m_FromObject = false;
	// The row's client script name (the client runs one when there is no server script)
	std::string m_ClientScriptName;
};

#endif // SCRIPTCOMPONENT_H
