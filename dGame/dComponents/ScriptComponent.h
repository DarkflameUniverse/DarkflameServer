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
#include <string>
#include "eReplicaComponentType.h"

struct ObjectLoadState;

namespace GameMessages {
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
 * Transitional (removed once every script registers its messages): a script message delivered to a script that has
 * not been converted calls its virtual hook, with the same arguments the hook got before.
 */
namespace ScriptLegacyHooks {
	using namespace GameMessages;
	void Call(CppScripts::Script& script, Entity& self, TimerDone& msg);
	void Call(CppScripts::Script& script, Entity& self, ProximityUpdate& msg);
	void Call(CppScripts::Script& script, Entity& self, CollisionPhantom& msg);
	void Call(CppScripts::Script& script, Entity& self, OffCollisionPhantom& msg);
	void Call(CppScripts::Script& script, Entity& self, OnHit& msg);
	void Call(CppScripts::Script& script, Entity& self, HitOrHealResult& msg);
	void Call(CppScripts::Script& script, Entity& self, PlayerDied& msg);
	void Call(CppScripts::Script& script, Entity& self, PlayerExit& msg);
	void Call(CppScripts::Script& script, Entity& self, RebuildStart& msg);
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelPlaced& msg);
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelPickedUp& msg);
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelRemoved& msg);
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelRemovedWhileEquipped& msg);
	void Call(CppScripts::Script& script, Entity& self, ArrivedAtDesiredWaypoint& msg);
	void Call(CppScripts::Script& script, Entity& self, PlatformAtLastWaypoint& msg);
	void Call(CppScripts::Script& script, Entity& self, Departed& msg);
	void Call(CppScripts::Script& script, Entity& self, SkillEventFired& msg);
	void Call(CppScripts::Script& script, Entity& self, CastSkill& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<Die>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<NotifyObject>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RebuildNotifyState>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<NotifyPetTamingMinigame>& msg);
	void Call(CppScripts::Script& script, Entity& self, ZoneLoadedInfo& msg);
	void Call(CppScripts::Script& script, Entity& self, ActivityNotify& msg);
	void Call(CppScripts::Script& script, Entity& self, ChildLoaded& msg);
	void Call(CppScripts::Script& script, Entity& self, ChildRemoved& msg);
	void Call(CppScripts::Script& script, Entity& self, EmoteReceived& msg);
	void Call(CppScripts::Script& script, Entity& self, RequestUseEvent& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<FireEventServerSide>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<MissionDialogueOK>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RespondToMission>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<PlayerLoaded>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<MessageBoxRespond>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ChoiceBoxRespond>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ActivityStateChangeRequest>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<CinematicUpdate>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RequestActivityExit>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ZonePropertyModelEquipped>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ZonePropertyModelRotated>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<PlayerRailArrivedNotification>& msg);
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ShootingGalleryFire>& msg);
}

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
	 * Gives a message to this object's script: the script's handler for it, or (transitional) the virtual hook of a
	 * script not converted yet. Returns whether the script handled it.
	 *
	 * Used by the handlers that own a client's message (validating it first) and by the object's own handlers for
	 * messages its script hears of (the forwarders RegisterScriptMessages adds). Everything else sends the message to
	 * the object with HandleMsg.
	 */
	template<typename Msg>
	bool CallScript(Msg& msg) {
		if (!m_Script) return false;
		if (const auto thunk = FindHandler(msg.msgId)) return thunk(*m_Script, *m_Parent, msg);
		if (!m_LegacyHooks) return false;
		ScriptLegacyHooks::Call(*m_Script, *m_Parent, msg);
		return true;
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

	// Transitional: whether the script is not converted and hears of messages through its virtual hooks
	bool UsesLegacyHooks() const { return m_LegacyHooks; }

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

	// The script's handlers (declared in RegisterMessages)
	std::vector<CppScripts::ScriptRegistrar::Entry> m_Handlers;
	// The messages this component registered a forwarder for on the object
	std::vector<MessageType::Game> m_ForwardedIds;
	// Transitional: the script is not converted (its virtual hooks are called)
	bool m_LegacyHooks = false;
	bool m_Started = false;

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
