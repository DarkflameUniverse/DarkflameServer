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
	Component::RegisterMsg(&ScriptComponent::OnGetObjectReportInfo);
	Component::RegisterMsg(&ScriptComponent::MsgRequestActivityExit);
	Component::RegisterMsg(&ScriptComponent::MsgMessageBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgChoiceBoxRespond);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelEquipped);
	Component::RegisterMsg(&ScriptComponent::MsgZonePropertyModelRotated);
	Component::RegisterMsg(&ScriptComponent::MsgActivityStateChangeRequest);
	Component::RegisterMsg(&ScriptComponent::MsgCinematicUpdate);
	Component::RegisterMsg(&ScriptComponent::MsgEmoteReceived);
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
	m_Parent->RequestActivityExit(m_Parent, event.msg.userID, event.msg.bUserCancel);
	return true;
}

bool ScriptComponent::MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event) {
	const auto& msg = event.msg;
	if (event.IsFromClient()) LOG("Button: %d; LOT: %u identifier: %s; userData: %s", msg.iButton, m_Parent->GetLOT(), GeneralUtils::UTF16ToWTF8(msg.identifier).c_str(), GeneralUtils::UTF16ToWTF8(msg.userData).c_str());
	// A client's answer, or the server passing one on (to the shooting galleries) with the player that answered
	auto* const user = event.IsFromClient() ? GameMessages::BoxAnswerer(event, m_Parent) : event.sender;
	if (!user) return false;

	m_Parent->OnMessageBoxResponse(user, msg.iButton, msg.identifier, msg.userData);
	return true;
}

bool ScriptComponent::MsgChoiceBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::ChoiceBoxRespond>& event) {
	const auto& msg = event.msg;
	LOG("Button: %d; LOT: %u buttonIdentifier: %s; userData: %s", msg.iButton, m_Parent->GetLOT(), GeneralUtils::UTF16ToWTF8(msg.buttonIdentifier).c_str(), GeneralUtils::UTF16ToWTF8(msg.identifier).c_str());
	auto* const user = GameMessages::BoxAnswerer(event, m_Parent);
	if (!user) return false;

	m_Parent->OnChoiceBoxResponse(user, msg.iButton, msg.buttonIdentifier, msg.identifier);
	return true;
}

bool ScriptComponent::MsgZonePropertyModelEquipped(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelEquipped>& event) {
	if (event.IsFromClient() && !ZonePropertyBuilder(event, m_Parent)) return false;
	m_Parent->OnZonePropertyModelEquipped();
	return true;
}

bool ScriptComponent::MsgZonePropertyModelRotated(GameMessages::NetGameMsgEvent<GameMessages::ZonePropertyModelRotated>& event) {
	auto* const player = ZonePropertyBuilder(event, m_Parent);
	if (!player) return false;
	m_Parent->OnZonePropertyModelRotated(player);
	return true;
}

bool ScriptComponent::MsgActivityStateChangeRequest(GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& msg = event.msg;
	m_Parent->OnActivityStateChangeRequest(msg.objectID, msg.value1, msg.value2, msg.stringValue);
	return true;
}

bool ScriptComponent::MsgCinematicUpdate(GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate>& event) {
	// A client's goes to its player's CharacterComponent, which passes it on here
	if (event.IsFromClient()) return false;
	const auto& msg = event.msg;
	m_Parent->OnCinematicUpdate(m_Parent, event.sender, msg.event, msg.pathName, msg.pathTime, msg.overallTime, msg.waypoint);
	return true;
}

bool ScriptComponent::MsgEmoteReceived(GameMessages::EmoteReceived& msg) {
	m_Parent->OnEmoteReceived(msg.emoteID, Game::entityManager->GetEntity(msg.senderID));
	return true;
}
