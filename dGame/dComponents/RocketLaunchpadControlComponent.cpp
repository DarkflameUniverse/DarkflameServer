#include "RocketLaunchpadControlComponent.h"
#include "ClientPackets.h"
#include "WorldPackets.h"
#include "ZoneInstanceManager.h"
#include "MasterPackets.h"

#include <sstream>

#include "GameMessages.h"
#include "ObjectMessages.h"
#include "ZoneMessages.h"
#include "CharacterComponent.h"
#include "dZoneManager.h"
#include "EntityManager.h"
#include "Item.h"
#include "Game.h"
#include "Logger.h"
#include "CDClientDatabase.h"
#include "ChatPackets.h"
#include "MissionComponent.h"
#include "PropertyEntranceComponent.h"
#include "MultiZoneEntranceComponent.h"
#include "dServer.h"
#include "BitStreamUtils.h"
#include "eObjectWorldState.h"
#include "CDClientManager.h"
#include "CDActivitiesTable.h"
#include "Character.h"
#include "ServiceType.h"
#include "MessageType/Master.h"

RocketLaunchpadControlComponent::RocketLaunchpadControlComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&RocketLaunchpadControlComponent::OnRequestUse);
}

// The RocketLaunchpadControlComponent row
void RocketLaunchpadControlComponent::LoadDataFromTemplate() {
	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT targetZone, defaultZoneID, targetScene, altLandingPrecondition, altLandingSpawnPointName, gmLevel, useLaunchPrecondition, launchPrecondition FROM RocketLaunchpadControlComponent WHERE id = ?;");
	query.bind(1, m_ComponentID);

	auto result = query.execQuery();

	if (!result.eof() && !result.fieldIsNull("targetZone")) {
		m_TargetZone = result.getIntField("targetZone");
		m_DefaultZone = result.getIntField("defaultZoneID");
		m_TargetScene = result.getStringField("targetScene");
		m_AltPrecondition = new PreconditionExpression(result.getStringField("altLandingPrecondition"));
		m_AltLandingScene = result.getStringField("altLandingSpawnPointName");
		m_GMLevel = result.getIntField("gmLevel", 0);
		if (result.getIntField("useLaunchPrecondition", 0) != 0) m_LaunchPrecondition = result.getStringField("launchPrecondition", "");
	}

	result.finalize();
}

// The level's keys. LWORocketLaunchComponentCommon::LoadConfigData reads them into the fields the row
// would fill, and the row replaces them only while rocketLaunchUseDBDefaults is true, its default. A pad
// that turns it off is ruled by its level: 31 pads in the 1.10.64 maps, whose zones and scenes are their rows' but
// whose launch preconditions only the level has (the Venture Explorer's and Avant Gardens' pads).
void RocketLaunchpadControlComponent::LoadConfigData() {
	if (!m_Parent->HasVar(u"rocketLaunchUseDBDefaults") || m_Parent->GetVarAs<bool>(u"rocketLaunchUseDBDefaults")) return;

	if (m_Parent->HasVar(u"targetZone")) {
		m_TargetZone = m_Parent->GetVarAs<int32_t>(u"targetZone");
		m_TargetZoneFromLevel = true;
	}
	m_DefaultZone = m_Parent->GetVarAs<int32_t>(u"propertyDefaultTargetZone");
	m_TargetScene = m_Parent->GetVarAsString(u"targetScene");
	m_GMLevel = m_Parent->GetVarAs<int32_t>(u"GMLevel");
	m_LaunchPrecondition = m_Parent->GetVarAs<bool>(u"rocketUseLaunchPrecondition") ? m_Parent->GetVarAsString(u"rocketLaunchPreCondition") : "";
	m_AltLandingScene = m_Parent->GetVarAsString(u"rocketAltLandingSpawnName");
	delete m_AltPrecondition;
	m_AltPrecondition = new PreconditionExpression(m_Parent->GetVarAsString(u"rocketAltLandingPrecondition"));
}

RocketLaunchpadControlComponent::~RocketLaunchpadControlComponent() {
	delete m_AltPrecondition;
}

GameMessages::FireEventClientSide RocketLaunchpadControlComponent::MakeRocketEquipped(const LWOOBJID launchpad, const LWOOBJID rocket, const LWOOBJID player, const LWOCLONEID cloneId, const int32_t worldIndex) {
	GameMessages::FireEventClientSide rocketEquipped(launchpad, u"RocketEquipped", rocket, player);
	if (cloneId != LWOCLONEID_INVALID) rocketEquipped.param1 = cloneId;
	rocketEquipped.param2 = worldIndex;
	return rocketEquipped;
}

bool RocketLaunchpadControlComponent::MayLaunch(Entity& player) const {
	if (static_cast<int32_t>(player.GetGMLevel()) < m_GMLevel) return false;
	return m_LaunchPrecondition.empty() || PreconditionExpression(m_LaunchPrecondition).Check(&player);
}

void RocketLaunchpadControlComponent::Launch(Entity* originator, LWOMAPID mapId, LWOCLONEID cloneId, int32_t worldIndex) {
	auto zone = mapId == LWOMAPID_INVALID ? m_TargetZone : mapId;

	if (zone == 0) {
		return;
	}

	if (!MayLaunch(*originator)) return;

	// This also gets triggered by a proximity monitor + item equip, I will set that up when havok is ready
	auto* characterComponent = originator->GetComponent<CharacterComponent>();
	auto* character = originator->GetCharacter();

	if (!characterComponent || !character) return;

	auto* rocket = characterComponent->GetRocket(originator);
	if (!rocket) {
		LOG("Unable to find rocket!");
		return;
	}

	// we have the ability to launch, so now we prep the zone: the clone the player is going to (a property), not an extra
	// clone 0 instance nobody asked for
	TellMasterToPrepZone(zone, cloneId == LWOCLONEID_INVALID ? 0 : cloneId);

	// Achievement unlocked: "All zones unlocked"
	if (!m_AltLandingScene.empty() && m_AltPrecondition->Check(originator)) {
		character->SetTargetScene(m_AltLandingScene);
	} else {
		character->SetTargetScene(m_TargetScene);
	}

	// A pad its level points somewhere (a server's own pads, the prototype hub's) is where the player comes back to:
	// the exits that send a player to their last world that was not an instance bring them back here
	if (m_TargetZoneFromLevel) {
		const auto& here = Game::zoneManager->GetZoneID();
		if (IsNonInstanceWorld(here.GetMapID(), here.GetCloneID())) character->SetLastNonInstanceZoneID(here.GetMapID());
	}

	character->SaveXMLToDatabase();

	SetSelectedMapId(originator->GetObjectID(), zone);

	// Equipping the rocket (RocketEquip) sent ChangeObjectWorldState(ATTACHED); live sent it before this event
	MakeRocketEquipped(m_Parent->GetObjectID(), rocket->GetId(), originator->GetObjectID(), cloneId, worldIndex).Send(UNASSIGNED_SYSTEM_ADDRESS);

	Game::entityManager->SerializeEntity(originator);
}

bool RocketLaunchpadControlComponent::ZonePlayer(Entity& player, const SystemAddress& sysAddr) {
	const LWOCLONEID cloneId = GetSelectedCloneId(player.GetObjectID());
	// Live's launches into or out of a property (a world with a clone) showed no landing
	const bool leavingProperty = Game::zoneManager->GetZoneID().GetCloneID() != 0;

	// The launchpad decides where its rockets go: its own zone, or the one the player picked on it
	LWOMAPID mapId = GetDefaultZone();

	if (mapId == 0) {
		mapId = GetSelectedMapId(player.GetObjectID());
	}

	if (mapId == 0) {
		mapId = Game::zoneManager->GetZoneID().GetMapID(); // Fallback to sending the player back to the same zone.
	}

	LOG("Player %llu has requested zone transfer to (%i, %i).", player.GetObjectID(), static_cast<int>(mapId), static_cast<int>(cloneId));

	auto* const character = player.GetCharacter();

	if (mapId <= 0 || !character) {
		return false;
	}

	// Live counted the rocket when the client asked to go (after the launch), before TransferToZone
	auto* const launcher = player.GetComponent<CharacterComponent>();
	if (launcher) launcher->UpdatePlayerStatistic(RocketsUsed);

	auto* const transferred = &player;
	ZoneInstanceManager::Instance()->RequestZoneTransfer(Game::server, mapId, cloneId, false, [=](bool mythranShift, uint32_t zoneID, uint32_t zoneInstance, uint32_t zoneClone, std::string serverIP, uint16_t serverPort) {
		if (serverIP.empty()) {
			ClientPackets::TransferToWorld::NoInstance(serverPort).Send(sysAddr);
			return;
		}

		LOG("Transferring %s to Zone %i (Instance %i | Clone %i | Mythran Shift: %s) with IP %s and Port %i", character->GetName().c_str(), zoneID, zoneInstance, zoneClone, mythranShift == true ? "true" : "false", serverIP.c_str(), serverPort);

		if (character) {
			auto* const characterComponent = transferred->GetComponent<CharacterComponent>();
			if (characterComponent) {
				characterComponent->AddVisitedLevel(LWOZONEID(zoneID, LWOINSTANCEID_INVALID, zoneClone));
				// The rocket lands the player in the new world; the next load of the character there shows it
				characterComponent->SetLandingPending(!leavingProperty && zoneClone == 0);
			}

			character->SetZoneID(zoneID);
			character->SetZoneInstance(zoneInstance);
			character->SetZoneClone(zoneClone);
			character->SaveXMLToDatabase();
		}

		GameMessages::SendZoneTransferNotice(transferred->GetObjectID(), static_cast<LWOMAPID>(zoneID), zoneClone, character ? GeneralUtils::ASCIIToUTF16(character->GetTargetScene()) : u"", sysAddr);

		ClientPackets::TransferToWorld transfer;
		transfer.serverIP = LUString(serverIP);
		transfer.serverPort = serverPort;
		transfer.mythranShift = mythranShift;
		transfer.Send(sysAddr);
		return;
		});
	return true;
}

bool RocketLaunchpadControlComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	// The player hears of the pad first, whatever the pad does next
	GameMessages::PlayerLaunchpadInteract interact;
	interact.target = originator->GetObjectID();
	interact.senderID = m_Parent->GetObjectID();
	interact.targetID = originator->GetObjectID();
	originator->HandleMsg(interact);
	// If we are have the property or the LUP component, we don't want to immediately launch
	// instead we let their OnUse handlers do their things
	// which components of an Object have their OnUse called when using them
	// so we don't need to call it here
	auto* propertyEntrance = m_Parent->GetComponent<PropertyEntranceComponent>();
	if (propertyEntrance) {
		return true;
	}

	auto* rocketLaunchLUP = m_Parent->GetComponent<MultiZoneEntranceComponent>();
	if (rocketLaunchLUP) {
		return true;
	}

	// No rocket no launch
	auto* rocket = originator->GetComponent<CharacterComponent>()->RocketEquip(originator);
	if (!rocket) {
		return true;
	}
	Launch(originator);
	return true;
}

void RocketLaunchpadControlComponent::SetSelectedMapId(LWOOBJID player, LWOMAPID mapID) {
	m_SelectedMapIds[player] = mapID;
}

LWOMAPID RocketLaunchpadControlComponent::GetSelectedMapId(LWOOBJID player) const {
	const auto index = m_SelectedMapIds.find(player);

	if (index == m_SelectedMapIds.end()) return 0;

	return index->second;
}

void RocketLaunchpadControlComponent::SetSelectedCloneId(LWOOBJID player, LWOCLONEID cloneId) {
	m_SelectedCloneIds[player] = cloneId;
}

LWOCLONEID RocketLaunchpadControlComponent::GetSelectedCloneId(LWOOBJID player) const {
	const auto index = m_SelectedCloneIds.find(player);

	if (index == m_SelectedCloneIds.end()) return 0;

	return index->second;
}

void RocketLaunchpadControlComponent::TellMasterToPrepZone(int zoneID, LWOCLONEID cloneID) {
	MasterPackets::PrepZone request;
	request.zoneID = zoneID;
	request.cloneID = cloneID;
	MasterPackets::SendToMaster(request);
}


LWOMAPID RocketLaunchpadControlComponent::GetTargetZone() const {
	return m_TargetZone;
}

LWOMAPID RocketLaunchpadControlComponent::GetDefaultZone() const {
	return m_DefaultZone;
}

bool RocketLaunchpadControlComponent::IsNonInstanceWorld(const LWOMAPID mapID, const LWOCLONEID cloneID) {
	if (cloneID != 0) return false;
	return CDClientManager::GetTable<CDActivitiesTable>()->Query([mapID](const CDActivities& activity) {
		return activity.instanceMapID == mapID;
	}).empty();
}
