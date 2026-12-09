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
	case SHOOTING_GALLERY_FIRE:
	// Messages the object or this component already registers a handler for, which calls the script
	case CHILD_REMOVED:
	case EMOTE_RECEIVED:
		return true;
	default:
		return false;
	}
}

namespace {
	// The script messages with a virtual hook that come through a forwarder of the script component (transitional:
	// registered for every script not converted yet)
	template<typename Msg>
	std::function<bool(GameMessages::GameMsg&)> TypedForwarder(ScriptComponent* const component) {
		return [component](GameMessages::GameMsg& msg) { return component->CallScript(static_cast<Msg&>(msg)); };
	}

	using ForwarderMaker = std::function<bool(GameMessages::GameMsg&)>(*)(ScriptComponent*);
	struct LegacyMessage {
		MessageType::Game msgId;
		ForwarderMaker make;
	};

	template<typename Msg>
	LegacyMessage Legacy() { return { Msg{}.msgId, &TypedForwarder<Msg> }; }

	const std::vector<LegacyMessage>& LegacyMessages() {
		using namespace GameMessages;
		static const std::vector<LegacyMessage> messages = {
			Legacy<TimerDone>(), Legacy<ProximityUpdate>(), Legacy<CollisionPhantom>(), Legacy<OffCollisionPhantom>(),
			Legacy<OnHit>(), Legacy<HitOrHealResult>(), Legacy<PlayerDied>(), Legacy<PlayerExit>(), Legacy<RebuildStart>(),
			Legacy<ZonePropertyModelPlaced>(), Legacy<ZonePropertyModelPickedUp>(), Legacy<ZonePropertyModelRemoved>(),
			Legacy<ZonePropertyModelRemovedWhileEquipped>(), Legacy<ArrivedAtDesiredWaypoint>(), Legacy<PlatformAtLastWaypoint>(),
			Legacy<Departed>(), Legacy<SkillEventFired>(), Legacy<CastSkill>(), Legacy<NetGameMsgEvent<Die>>(),
			Legacy<NetGameMsgEvent<NotifyObject>>(), Legacy<NetGameMsgEvent<RebuildNotifyState>>(),
			Legacy<NetGameMsgEvent<NotifyPetTamingMinigame>>(), Legacy<ZoneLoadedInfo>(), Legacy<ActivityNotify>(),
			Legacy<ChildLoaded>(),
		};
		return messages;
	}
}

void ScriptComponent::AddForwarder(const MessageType::Game msgId) {
	if (std::ranges::find(m_ForwardedIds, msgId) != m_ForwardedIds.end()) return;
	m_ForwardedIds.push_back(msgId);
	for (const auto& legacy : LegacyMessages()) {
		if (legacy.msgId != msgId) continue;
		m_Parent->RegisterMsg(msgId, legacy.make(this));
		return;
	}
	// A message with no virtual hook: only a registered handler takes it
	m_Parent->RegisterMsg(msgId, [this](GameMessages::GameMsg& msg) {
		const auto thunk = FindHandler(msg.msgId);
		return thunk && m_Script && thunk(*m_Script, *m_Parent, msg);
	});
}

void ScriptComponent::RegisterScriptMessages() {
	m_Handlers.clear();
	m_LegacyHooks = false;
	if (!m_Script) return;
	CppScripts::ScriptRegistrar registrar;
	m_Script->RegisterMessages(registrar);
	m_Handlers = registrar.GetEntries();
	m_LegacyHooks = registrar.UsesLegacyHooks();

	// Transitional: a script not converted hears of every script message through its virtual hooks
	if (m_LegacyHooks) {
		for (const auto& legacy : LegacyMessages()) AddForwarder(legacy.msgId);
	}
	for (const auto& entry : m_Handlers) {
		if (!IsOwnerForwarded(entry.msgId)) AddForwarder(entry.msgId);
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
	// A client's answer, or the server passing one on (to the shooting galleries) with the player that answered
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

// Transitional: the virtual hooks of scripts not converted, called with the arguments they got before
namespace ScriptLegacyHooks {
	void Call(CppScripts::Script& script, Entity& self, TimerDone& msg) { script.OnTimerDone(&self, msg.name); }
	void Call(CppScripts::Script& script, Entity& self, ProximityUpdate& msg) { script.OnProximityUpdate(&self, msg.other, msg.name, msg.status); }
	void Call(CppScripts::Script& script, Entity& self, CollisionPhantom& msg) { script.OnCollisionPhantom(&self, msg.other); }
	void Call(CppScripts::Script& script, Entity& self, OffCollisionPhantom& msg) { script.OnOffCollisionPhantom(&self, msg.other); }
	void Call(CppScripts::Script& script, Entity& self, OnHit& msg) { script.OnHit(&self, msg.attacker); }
	void Call(CppScripts::Script& script, Entity& self, HitOrHealResult& msg) { script.OnHitOrHealResult(&self, msg.attacker, msg.damage); }
	void Call(CppScripts::Script& script, Entity& self, PlayerDied& msg) { script.OnPlayerDied(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, PlayerExit& msg) { script.OnPlayerExit(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, RebuildStart& msg) { script.OnQuickBuildStart(&self, msg.user); }
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelPlaced& msg) { script.OnZonePropertyModelPlaced(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelPickedUp& msg) { script.OnZonePropertyModelPickedUp(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelRemoved& msg) { script.OnZonePropertyModelRemoved(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, ZonePropertyModelRemovedWhileEquipped& msg) { script.OnZonePropertyModelRemovedWhileEquipped(&self, msg.player); }
	void Call(CppScripts::Script& script, Entity& self, ArrivedAtDesiredWaypoint& msg) { script.OnArrivedAtDesiredWaypoint(&self, msg.waypoint); }
	void Call(CppScripts::Script& script, Entity& self, PlatformAtLastWaypoint& msg) { script.OnPlatformAtLastWaypoint(&self); }
	void Call(CppScripts::Script& script, Entity& self, Departed& msg) { script.OnDeparted(&self, msg.waypoint); }
	void Call(CppScripts::Script& script, Entity& self, SkillEventFired& msg) { script.OnSkillEventFired(&self, msg.caster, msg.message); }
	void Call(CppScripts::Script& script, Entity& self, CastSkill& msg) { script.OnSkillCast(&self, msg.skillID); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<Die>& msg) { script.OnDie(&self, msg.sender); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<NotifyObject>& msg) {
		script.OnNotifyObject(&self, msg.sender, GeneralUtils::UTF16ToWTF8(msg.msg.name), msg.msg.param1, msg.msg.param2);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RebuildNotifyState>& msg) { script.OnQuickBuildNotifyState(&self, msg.msg.state); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<NotifyPetTamingMinigame>& msg) { script.OnNotifyPetTamingMinigame(&self, msg.sender, msg.msg.notifyType); }
	void Call(CppScripts::Script& script, Entity& self, ZoneLoadedInfo& msg) { script.OnZoneLoadedInfo(&self, msg); }
	void Call(CppScripts::Script& script, Entity& self, ActivityNotify& msg) { script.OnActivityNotify(&self, msg); }
	void Call(CppScripts::Script& script, Entity& self, ChildLoaded& msg) { script.OnChildLoaded(self, msg); }
	void Call(CppScripts::Script& script, Entity& self, ChildRemoved& msg) { script.OnChildRemoved(self, msg); }
	void Call(CppScripts::Script& script, Entity& self, EmoteReceived& msg) { script.OnEmoteReceived(&self, msg.emoteID, Game::entityManager->GetEntity(msg.senderID)); }
	void Call(CppScripts::Script& script, Entity& self, RequestUseEvent& msg) { script.OnUse(&self, msg.user); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<FireEventServerSide>& msg) {
		script.OnFireEventServerSide(&self, msg.sender, GeneralUtils::UTF16ToWTF8(msg.msg.args), msg.msg.param1, msg.msg.param2, msg.msg.param3);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<MissionDialogueOK>& msg) { script.OnMissionDialogueOK(&self, msg.sender, msg.msg.missionID, msg.msg.iMissionState); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RespondToMission>& msg) {
		script.OnRespondToMission(&self, msg.msg.missionID, Game::entityManager->GetEntity(msg.msg.playerID), msg.msg.rewardItem);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<PlayerLoaded>& msg) { script.OnPlayerLoaded(&self, msg.sender); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<MessageBoxRespond>& msg) {
		script.OnMessageBoxResponse(&self, msg.sender, msg.msg.iButton, msg.msg.identifier, msg.msg.userData);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ChoiceBoxRespond>& msg) {
		script.OnChoiceBoxResponse(&self, msg.sender, msg.msg.iButton, msg.msg.buttonIdentifier, msg.msg.identifier);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ActivityStateChangeRequest>& msg) {
		script.OnActivityStateChangeRequest(&self, msg.msg.objectID, msg.msg.value1, msg.msg.value2, msg.msg.stringValue);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<CinematicUpdate>& msg) {
		script.OnCinematicUpdate(&self, msg.sender, msg.msg.event, msg.msg.pathName, msg.msg.pathTime, msg.msg.overallTime, msg.msg.waypoint);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<RequestActivityExit>& msg) { script.OnRequestActivityExit(&self, msg.msg.userID, msg.msg.bUserCancel); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ZonePropertyModelEquipped>& msg) { script.OnZonePropertyModelEquipped(&self); }
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ZonePropertyModelRotated>& msg) {
		// A client's names its sender (checked); a server send names the player by ID
		script.OnZonePropertyModelRotated(&self, msg.IsFromClient() ? msg.sender : Game::entityManager->GetEntity(msg.msg.playerID));
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<PlayerRailArrivedNotification>& msg) {
		script.OnPlayerRailArrived(&self, msg.sender, msg.msg.pathName, msg.msg.waypointNumber);
	}
	void Call(CppScripts::Script& script, Entity& self, NetGameMsgEvent<ShootingGalleryFire>& msg) { script.OnShootingGalleryFire(self, msg.msg); }
}
