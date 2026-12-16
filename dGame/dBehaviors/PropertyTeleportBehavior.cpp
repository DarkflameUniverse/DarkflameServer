#include "PropertyTeleportBehavior.h"
#include "WorldPackets.h"

#include "BehaviorBranchContext.h"
#include "BehaviorContext.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ChatPackets.h"
#include "ClientPackets.h"
#include "EntityManager.h"
#include "Game.h"
#include "ZoneInstanceManager.h"
#include "dZoneManager.h"

void PropertyTeleportBehavior::Handle(BehaviorContext* context, RakNet::BitStream& bitStream, BehaviorBranchContext branch) {
	auto* caster = Game::entityManager->GetEntity(context->caster);
	if (!caster) return;

	auto* character = caster->GetCharacter();
	if (!character) return;

	LWOOBJID objId = caster->GetObjectID();

	LWOMAPID targetMapId = m_MapId;
	LWOCLONEID targetCloneId = character->GetPropertyCloneID();

	if (Game::zoneManager->GetZoneID().GetCloneID() == character->GetPropertyCloneID()) {
		targetMapId = character->GetLastNonInstanceZoneID();
		targetCloneId = 0;
	} else {
		character->SetLastNonInstanceZoneID(Game::zoneManager->GetZoneID().GetMapID());
	}

	ZoneInstanceManager::Instance()->RequestZoneTransfer(Game::server, targetMapId, targetCloneId, false, [objId](bool mythranShift, uint32_t zoneID, uint32_t zoneInstance, uint32_t zoneClone, std::string serverIP, uint16_t serverPort) {

		auto* entity = Game::entityManager->GetEntity(objId);
		if (!entity) return;

		const auto sysAddr = entity->GetSystemAddress();

		if (serverIP.empty()) {
			ClientPackets::TransferToWorld::NoInstance(serverPort).Send(sysAddr);
			return;
		}

		if (zoneClone != 0) ChatPackets::Client::SystemMessage(u"Transfering to your property!").Send(sysAddr);
		else ChatPackets::Client::SystemMessage(u"Transfering back to previous world!").Send(sysAddr);

		LOG("Transferring %s to Zone %i (Instance %i | Clone %i | Mythran Shift: %s) with IP %s and Port %i", sysAddr.ToString(), zoneID, zoneInstance, zoneClone, mythranShift == true ? "true" : "false", serverIP.c_str(), serverPort);
		if (entity->GetCharacter()) {
			auto* characterComponent = entity->GetComponent<CharacterComponent>();
			if (characterComponent) {
				characterComponent->AddVisitedLevel(LWOZONEID(zoneID, LWOINSTANCEID_INVALID, zoneClone));
				characterComponent->SetLastRocketConfig(u"");
			}

			entity->GetCharacter()->SetZoneID(zoneID);
			entity->GetCharacter()->SetZoneInstance(zoneInstance);
			entity->GetCharacter()->SetZoneClone(zoneClone);
		}

		entity->GetCharacter()->SaveXMLToDatabase();

		ClientPackets::TransferToWorld transfer;
		transfer.serverIP = LUString(serverIP);
		transfer.serverPort = serverPort;
		transfer.mythranShift = mythranShift;
		transfer.Send(sysAddr);
		return;
		});
}

void PropertyTeleportBehavior::Load() {
	this->m_CancelIfInteracting = GetBoolean("cancel_if_interacting"); // TODO unused
	this->m_MapId = LWOMAPID(GetInt("mapID"));
}
