/*
 * Darkflame Universe
 * Copyright 2018
 */

#include "Entity.h"
#include "ScriptComponent.h"
#include "CDClientManager.h"
#include "CDScriptComponentTable.h"
#include "GameMessages.h"
#include "Amf3.h"
#include "Logger.h"
#include "ActivityMessages.h"
#include "EffectsMessages.h"
#include "GeneralUtils.h"
#include "ReceivedMsg.h"
#include "Game.h"
#include "EntityManager.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "ScriptMessages.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "QuickBuildMessages.h"
#include "PetMessages.h"
#include "MissionMessages.h"
#include "ZoneMessages.h"
#include "MovementMessages.h"

#include <algorithm>
#include <ranges>
#include <set>
#include "ObjectLoadState.h"
#include "dZoneManager.h"
#include "CDZoneTableTable.h"

namespace {
	// The player whose zone property message to act on: for a client's, the player at its address when the message
	// names that player and the player can build on the property; for a server-internal send, the player it names
	template<typename Msg>
	Entity* ZonePropertyBuilder(const GameMessages::NetGameMsgEvent<Msg>& event, const Entity* const target) {
		if (!event.IsFromClient()) return Game::entityManager->GetEntity(event.msg.playerID);
		// A client sends them to the zone's control object
		if (target != Game::entityManager->GetZoneControlEntity()) return nullptr;
		const auto* const property = PropertyManagementComponent::Instance();
		if (!event.sender || event.msg.playerID != event.sender->GetObjectID() || !property || !property->CanBuild(*event.sender)) return nullptr;
		return event.sender;
	}
}

ScriptComponent::ScriptComponent(Entity* parent, const int32_t componentID, const std::string& scriptName, bool serialized, bool client) : Component(parent, componentID) {
	m_Serialized = serialized;
	m_Client = client;
	m_ScriptName = scriptName;

	SetScript(scriptName);
	// Made by the zone control's allocator or by hand: its messages are registered now (Startup adds nothing twice)
	RegisterScriptMessages();
	Component::RegisterMsg(&ScriptComponent::OnGetObjectReportInfo);
	Component::RegisterMsg(&ScriptComponent::MsgRequestActivityExit);
	Component::RegisterMsg(&ScriptComponent::MsgMessageBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgChoiceBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelEquipped);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelRotated);
	Component::RegisterMsg(&ScriptComponent::MsgActivityStateChangeRequest);
	Component::RegisterMsg(&ScriptComponent::MsgCinematicUpdate);
	Component::RegisterMsg(&ScriptComponent::MsgEmoteReceived);
	Component::RegisterMsg(&ScriptComponent::MsgUseStateMachine);
	Component::RegisterMsg(&ScriptComponent::MsgAddState);
	Component::RegisterMsg(&ScriptComponent::MsgAddSubState);
	Component::RegisterMsg(&ScriptComponent::MsgAddMessage);
	Component::RegisterMsg(&ScriptComponent::MsgSetState);
	Component::RegisterMsg(&ScriptComponent::MsgSetSubState);
	Component::RegisterMsg(&ScriptComponent::MsgUseStateLogger);
}

ScriptComponent::ScriptComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	m_Serialized = true;
	m_Client = false;
	m_FromObject = true;
	m_Script = nullptr;
	Component::RegisterMsg(&ScriptComponent::OnGetObjectReportInfo);
	Component::RegisterMsg(&ScriptComponent::MsgRequestActivityExit);
	Component::RegisterMsg(&ScriptComponent::MsgMessageBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgChoiceBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelEquipped);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelRotated);
	Component::RegisterMsg(&ScriptComponent::MsgActivityStateChangeRequest);
	Component::RegisterMsg(&ScriptComponent::MsgCinematicUpdate);
	Component::RegisterMsg(&ScriptComponent::MsgEmoteReceived);
	Component::RegisterMsg(&ScriptComponent::MsgUseStateMachine);
	Component::RegisterMsg(&ScriptComponent::MsgAddState);
	Component::RegisterMsg(&ScriptComponent::MsgAddSubState);
	Component::RegisterMsg(&ScriptComponent::MsgAddMessage);
	Component::RegisterMsg(&ScriptComponent::MsgSetState);
	Component::RegisterMsg(&ScriptComponent::MsgSetSubState);
	Component::RegisterMsg(&ScriptComponent::MsgUseStateLogger);
}

// The ScriptComponent row's server and client scripts (a character has neither)
void ScriptComponent::LoadDataFromTemplate() {
	if (!m_FromObject || m_ComponentID <= 0 || m_Parent->GetCharacter()) return;
	const auto row = CDClientManager::GetTable<CDScriptComponentTable>()->GetByID(m_ComponentID);
	m_ScriptName = row.script_name;
	m_ClientScriptName = row.client_script_name;
}

const std::string& ScriptComponent::ChooseServerScript(const std::string& rowScript, const std::string& customScript) {
	return customScript.empty() ? rowScript : customScript;
}

bool ScriptComponent::FirstUnportedReplacement(const LOT lot) {
	static std::set<LOT> loggedLots;
	return loggedLots.insert(lot).second;
}

// A non-empty custom_script_server replaces the row's server script; a client script (the row's or
// custom_script_client, or any object's without a server script) makes it a client script component
void ScriptComponent::LoadConfigData() {
	if (!m_FromObject) return;
	const bool isCharacter = m_Parent->GetCharacter() != nullptr;
	bool client = false;
	if ((m_ComponentID > 0 || isCharacter) && m_ScriptName.empty() && !isCharacter) client = true;

	const auto customScriptServer = m_Parent->GetVarAsString(u"custom_script_server");
	if (!m_Parent->GetVarAsString(u"custom_script_client").empty()) client = true;
	const auto& serverScript = ChooseServerScript(m_ScriptName, customScriptServer);
	if (serverScript != m_ScriptName) {
		if (!m_ScriptName.empty() && !CppScripts::IsPorted(serverScript) && FirstUnportedReplacement(m_Parent->GetLOT())) {
			LOG_DEBUG("LOT %i: custom server script '%s' (not ported) replaces its row script '%s' (%s)", m_Parent->GetLOT(),
				serverScript.c_str(), m_ScriptName.c_str(), CppScripts::IsPorted(m_ScriptName) ? "ported" : "not ported");
		}
		m_ScriptName = serverScript;
	}

	m_Client = client && m_ScriptName.empty();
	SetScript(m_ScriptName);
	// A client-only script whose use the server still answers
	if (m_ScriptName.empty()) {
		if (auto* const serverPart = CppScripts::GetClientScriptServerPart(m_ClientScriptName)) {
			m_Script = serverPart;
			if (m_Started) RegisterScriptMessages();
		}
	}

	// Sent only when the client makes a script component too: its registry script (not one with id 0), or a custom
	// script key, even an empty one, in the config the client has (ObjectLoader2::AddCustomScriptComponent, LOT 176
	// never): one sent with the construction or its zone spawner's. A character's script stays on the server.
	const auto clientCustomScript = [this](const std::u16string& key) { return m_Parent->IsVarKnownToClient(key); };
	m_Serialized = (m_ComponentID > 0 && !isCharacter)
		|| (m_Parent->GetLOT() != 176 && (clientCustomScript(u"custom_script_server") || clientCustomScript(u"custom_script_client")));
}

void ScriptComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	// A server-only script (the zone control object's) sends nothing: the client made no script component for it
	if (!m_Serialized) return;
	if (bIsInitialUpdate) {
		const auto& networkSettings = m_Parent->GetNetworkSettings();
		auto hasNetworkSettings = !networkSettings.values.empty();
		outBitStream.Write(hasNetworkSettings);

		if (hasNetworkSettings) {

			// First write the most inner LDF data
			RakNet::BitStream ldfData;
			ldfData.Write<uint8_t>(0);
			ldfData.Write<uint32_t>(networkSettings.values.size());

			for (const auto& networkSetting : networkSettings.values | std::views::values) {
				networkSetting->WriteToPacket(ldfData);
			}

			// Finally write everything to the stream
			outBitStream.Write<uint32_t>(ldfData.GetNumberOfBytesUsed());
			outBitStream.Write(ldfData);
		}
	}
}

CppScripts::Script* const ScriptComponent::GetScript() {
	return m_Script;
}

void ScriptComponent::SetScript(const std::string& scriptName) {
	// Scripts are managed by the CppScripts class and are effecitvely singletons
	// and they may also be used by other script components so DON'T delete them.
	m_Script = CppScripts::GetScript(m_Parent, scriptName);
	if (m_Started) RegisterScriptMessages();
}

void ScriptComponent::SetScript(CppScripts::Script* const script) {
	m_Script = script;
	// A script set on a live object registers its messages at once
	RegisterScriptMessages();
}

void ScriptComponent::Startup() {
	m_Started = true;
	RegisterScriptMessages();
}

ScriptComponent* ScriptComponent::Of(Entity& entity) {
	return entity.GetComponent<ScriptComponent>();
}

bool ScriptComponent::IsOwnerForwarded(const MessageType::Game msgId) {
	using enum MessageType::Game;
	switch (msgId) {
	// A client's message, validated by the component (or object) that owns it, which then calls the script
	case REQUEST_USE:
	case FIRE_EVENT_SERVER_SIDE:
	case MISSION_DIALOGUE_OK:
	case RESPOND_TO_MISSION:
	case PLAYER_LOADED:
	case MESSAGE_BOX_RESPOND:
	case CHOICE_BOX_RESPOND:
	case ACTIVITY_STATE_CHANGE_REQUEST:
	case CINEMATIC_UPDATE:
	case REQUEST_ACTIVITY_EXIT:
	case ZONE_PROPERTY_MODEL_EQUIPPED:
	case ZONE_PROPERTY_MODEL_ROTATED:
	case PLAYER_RAIL_ARRIVED_NOTIFICATION:
	case REBUILD_CANCEL:
	case SHOOTING_GALLERY_FIRE:
	// Messages the object or this component already registers a handler for, which calls the script
	case CHILD_REMOVED:
	case EMOTE_RECEIVED:
		return true;
	default:
		return false;
	}
}

void ScriptComponent::AddForwarder(const MessageType::Game msgId) {
	if (std::ranges::find(m_ForwardedIds, msgId) != m_ForwardedIds.end()) return;
	m_ForwardedIds.push_back(msgId);
	// Only a registered handler takes it
	m_Parent->RegisterMsg(msgId, [this](GameMessages::GameMsg& msg) {
		const auto thunk = FindHandler(msg.msgId);
		return thunk && m_Script && thunk(*m_Script, *m_Parent, msg);
	});
}

void ScriptComponent::AddUseForwarder() {
	const auto id = MessageType::Game::REQUEST_USE;
	if (std::ranges::find(m_ForwardedIds, id) != m_ForwardedIds.end()) return;
	m_ForwardedIds.push_back(id);
	m_Parent->RegisterMsg(id, [this](GameMessages::GameMsg& msg) {
		if (static_cast<GameMessages::RequestUseEvent&>(msg).msg.IsMissionChoice()) return false;
		const auto thunk = FindHandler(msg.msgId);
		return thunk && m_Script && thunk(*m_Script, *m_Parent, msg);
	}, MsgOrder::Script);
}

void ScriptComponent::RegisterScriptMessages() {
	m_Handlers.clear();
	if (!m_Script) return;
	CppScripts::ScriptRegistrar registrar;
	m_Script->RegisterMessages(registrar);
	m_Handlers = registrar.GetEntries();

	for (const auto& entry : m_Handlers) {
		if (entry.msgId == MessageType::Game::REQUEST_USE) AddUseForwarder();
		else if (!IsOwnerForwarded(entry.msgId)) AddForwarder(entry.msgId);
	}
}

bool ScriptComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {

	auto& scriptInfo = reportInfo.info->PushDebug("Script");
	scriptInfo.PushDebug<AMFStringValue>("Script Name") = m_ScriptName.empty() ? "None" : m_ScriptName;
	auto& networkSettings = scriptInfo.PushDebug("Network Settings");
	for (const auto& setting : m_Parent->GetNetworkSettings().values | std::views::values) {
		networkSettings.PushDebug<AMFStringValue>(GeneralUtils::UTF16ToWTF8(setting->GetKey())) = setting->GetValueAsString();
	}

	return true;
}

void ScriptComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	// LWOScriptComponent's allocator: a script component for a registry entry, a character, or a custom script in
	// the level config; the component picks its script
	CDScriptComponentTable* const scriptCompTable = CDClientManager::GetTable<CDScriptComponentTable>();
	const int32_t scriptComponentID = state.GetComponentID(eReplicaComponentType::SCRIPT, -1);
	const bool hasCustomScript = !entity.GetVarAsString(u"custom_script_server").empty() || !entity.GetVarAsString(u"custom_script_client").empty();
	// The client makes one for a custom script key in the config it has, even an empty one (AddCustomScriptComponent)
	const auto clientCustomScript = [&entity](const std::u16string& key) { return entity.IsVarKnownToClient(key); };
	const bool clientHasCustomScript = entity.GetLOT() != 176 && (clientCustomScript(u"custom_script_server") || clientCustomScript(u"custom_script_client"));
	if (scriptComponentID >= 0 || entity.GetCharacter() || hasCustomScript || clientHasCustomScript) {
		entity.AddComponent<ScriptComponent>(scriptComponentID);
		// The client's script allocator adds these only when it makes a script component: a registry script with a
		// non-zero id or a custom script in the config it has (a character's script is the server's own)
		if (scriptComponentID > 0 || clientHasCustomScript) {
			ObjectLoadState::AddProximityAndPathfinding(entity);
		}
	}

	// ZoneControl script
	if (entity.GetLOT() == 2365) {
		const auto& zoneID = Game::zoneManager->GetZoneID();
		const CDZoneTable* const zoneData = CDZoneTableTable::Query(zoneID.GetMapID());

		if (zoneData != nullptr) {
			const int32_t zoneScriptID = zoneData->scriptID;
			CDScriptComponent zoneScriptData = scriptCompTable->GetByID(zoneScriptID);
			// A server script only: the client has no script component on the zone control object (live sent none)
			entity.AddComponent<ScriptComponent>(zoneScriptID, zoneScriptData.script_name, false, false);
		}
	}
}

bool ScriptComponent::MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event) {
	if (!event.msg.bUserCancel) return false;

	// A player asks to leave the activity themselves
	auto* const player = Game::entityManager->GetEntity(event.msg.userID);
	if (!player || !player->IsPlayer() || (event.IsFromClient() && player != event.sender)) {
		LOG("Player %llu of an activity exit is not the player that sent it", event.msg.userID);
		return false;
	}
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event) {
	const auto& msg = event.msg;
	if (event.IsFromClient()) LOG("Button: %d; LOT: %u identifier: %s; userData: %s", msg.iButton, m_Parent->GetLOT(), GeneralUtils::UTF16ToWTF8(msg.identifier).c_str(), GeneralUtils::UTF16ToWTF8(msg.userData).c_str());
	// A client's answer, or a server's own naming the player that answered
	auto* const user = event.IsFromClient() ? GameMessages::BoxAnswerer(event, m_Parent) : event.sender;
	if (!user) return false;

	// The script hears of it with the player that answered as sender (BoxAnswerer is the client's own player)
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgChoiceBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::ChoiceBoxRespond>& event) {
	const auto& msg = event.msg;
	LOG("Button: %d; LOT: %u buttonIdentifier: %s; userData: %s", msg.iButton, m_Parent->GetLOT(), GeneralUtils::UTF16ToWTF8(msg.buttonIdentifier).c_str(), GeneralUtils::UTF16ToWTF8(msg.identifier).c_str());
	auto* const user = GameMessages::BoxAnswerer(event, m_Parent);
	if (!user) return false;

	CallScript(event);
	return true;
}

bool ScriptComponent::MsgZonePropertyModelEquipped(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelEquipped>& event) {
	if (event.IsFromClient() && !ZonePropertyBuilder(event, m_Parent)) return false;
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgZonePropertyModelRotated(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelRotated>& event) {
	auto* const player = ZonePropertyBuilder(event, m_Parent);
	if (!player) return false;
	// The script hears of it with that player: the sender of a client's (checked to be the one named), the one a server
	// send names
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgActivityStateChangeRequest(GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgCinematicUpdate(GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate>& event) {
	// A client's goes to its player's CharacterComponent, which passes it on here
	if (event.IsFromClient()) return false;
	CallScript(event);
	return true;
}

bool ScriptComponent::MsgEmoteReceived(GameMessages::EmoteReceived& msg) {
	CallScript(msg);
	return true;
}

bool ScriptComponent::MsgUseStateMachine(GameMessages::UseStateMachine& msg) {
	if (m_StateMachine) {
		LOG("Attempted to create multiple state machines (object %llu)", m_Parent->GetObjectID());
		return true;
	}
	m_StateMachine = std::make_unique<StateMachine>();
	return true;
}

bool ScriptComponent::MsgAddState(GameMessages::AddState& msg) {
	if (!m_StateMachine) m_StateMachine = std::make_unique<StateMachine>();
	auto& machine = *m_StateMachine;
	if (std::ranges::any_of(machine.states, [&msg](const auto& state) { return state.name == msg.stateName; })) {
		LOG("Adding state %s more than once (object %llu)", msg.stateName.c_str(), m_Parent->GetObjectID());
		return true;
	}
	machine.states.push_back({ msg.stateName, msg.functionName, {} });
	machine.lastAdded = static_cast<int32_t>(machine.states.size()) - 1;
	machine.current = machine.lastAdded;
	return true;
}

bool ScriptComponent::MsgAddSubState(GameMessages::AddSubState& msg) {
	if (!m_StateMachine || m_StateMachine->lastAdded < 0) {
		LOG("Adding sub-state %s before any state (object %llu)", msg.subStateName.c_str(), m_Parent->GetObjectID());
		return true;
	}
	auto& subStates = m_StateMachine->states[m_StateMachine->lastAdded].subStates;
	if (std::ranges::any_of(subStates, [&msg](const auto& sub) { return sub.first == msg.subStateName; })) {
		LOG("Adding sub-state %s more than once (object %llu)", msg.subStateName.c_str(), m_Parent->GetObjectID());
		return true;
	}
	subStates.emplace_back(msg.subStateName, msg.functionName);
	return true;
}

bool ScriptComponent::MsgAddMessage(GameMessages::AddMessage& msg) {
	if (!m_StateMachine) return true;
	std::vector<std::string> names;
	for (const auto& entry : GeneralUtils::SplitString(msg.messageName, ':')) {
		// "onTimerDone" names TimerDone
		if (entry.size() > 2) names.push_back(entry.substr(2));
	}
	std::ranges::sort(names);
	names.erase(std::unique(names.begin(), names.end()), names.end());
	if (m_Script) {
		CppScripts::ScriptRegistrar registrar;
		m_Script->RegisterNamedMessages(names, registrar);
		for (const auto& entry : registrar.GetEntries()) {
			if (FindHandler(entry.msgId)) continue;
			m_Handlers.push_back(entry);
			if (entry.msgId == MessageType::Game::REQUEST_USE) AddUseForwarder();
			else if (!IsOwnerForwarded(entry.msgId)) AddForwarder(entry.msgId);
		}
	}
	m_StateMachine->messages.insert(m_StateMachine->messages.end(), names.begin(), names.end());
	m_StateMachine->begun = true;
	return true;
}

bool ScriptComponent::MsgSetState(GameMessages::SetState& msg) {
	if (!m_StateMachine || !m_StateMachine->begun) {
		LOG("SetState -- You must call beginStateMachine to set the initial state (object %llu)", m_Parent->GetObjectID());
		return true;
	}
	auto& machine = *m_StateMachine;
	const auto it = std::ranges::find_if(machine.states, [&msg](const auto& state) { return state.name == msg.stateName; });
	if (it == machine.states.end()) {
		LOG("Attempting to set state to non-existent state named %s (object %llu)", msg.stateName.c_str(), m_Parent->GetObjectID());
		return true;
	}
	if (machine.entered && machine.current >= 0 && m_Script) {
		const auto old = machine.states[machine.current].functionName;
		m_Script->OnStateFunction(*m_Parent, old, "onExit");
	}
	// The exit may have changed the machine (another SetState): this one still goes on
	if (!m_StateMachine) return true;
	machine.current = static_cast<int32_t>(std::distance(machine.states.begin(), it));
	machine.currentSub = -1;
	machine.entered = true;
	if (machine.logging) LOG("***Set State to %s ***", msg.stateName.c_str());
	if (m_Script) m_Script->OnStateFunction(*m_Parent, machine.states[machine.current].functionName, "onEnter");
	return true;
}

bool ScriptComponent::MsgSetSubState(GameMessages::SetSubState& msg) {
	if (!m_StateMachine || !m_StateMachine->begun) {
		LOG("SetSubState -- You must call beginStateMachine to set the initial state (object %llu)", m_Parent->GetObjectID());
		return true;
	}
	auto& machine = *m_StateMachine;
	if (!machine.entered || machine.current < 0) {
		LOG("Attempting to set a sub-state before any state was ever set (object %llu)", m_Parent->GetObjectID());
		return true;
	}
	const auto& subStates = machine.states[machine.current].subStates;
	const auto it = std::ranges::find_if(subStates, [&msg](const auto& sub) { return sub.first == msg.subStateName; });
	if (it == subStates.end()) {
		LOG("Attempting to set state to non-existent SUB-state named %s (object %llu)", msg.subStateName.c_str(), m_Parent->GetObjectID());
		return true;
	}
	const auto index = static_cast<int32_t>(std::distance(subStates.begin(), it));
	const auto functionName = it->second;
	if (machine.currentSub >= 0 && m_Script) {
		const auto old = subStates[machine.currentSub].second;
		m_Script->OnStateFunction(*m_Parent, old, "onExit");
	}
	machine.currentSub = index;
	if (machine.logging) LOG("---Set SUB-State to %s ---", msg.subStateName.c_str());
	if (m_Script) m_Script->OnStateFunction(*m_Parent, functionName, "onEnter");
	return true;
}

bool ScriptComponent::MsgUseStateLogger(GameMessages::UseStateLogger& msg) {
	if (!m_StateMachine) m_StateMachine = std::make_unique<StateMachine>();
	m_StateMachine->logging = true;
	LOG("******Begin Logging state machine (object %llu)", m_Parent->GetObjectID());
	return true;
}

std::optional<std::pair<std::string, std::string>> ScriptComponent::StateTables() const {
	if (!m_StateMachine) return std::pair<std::string, std::string>{};
	const auto& machine = *m_StateMachine;
	if (!machine.begun || machine.current < 0) return std::nullopt;
	const auto& state = machine.states[machine.current];
	std::string sub;
	if (machine.currentSub >= 0 && machine.currentSub < static_cast<int32_t>(state.subStates.size())) sub = state.subStates[machine.currentSub].second;
	return std::pair<std::string, std::string>{ sub, state.functionName };
}
