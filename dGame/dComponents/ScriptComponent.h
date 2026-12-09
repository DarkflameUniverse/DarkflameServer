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
	void SetScript(CppScripts::Script* const script) { m_Script = script; }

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
