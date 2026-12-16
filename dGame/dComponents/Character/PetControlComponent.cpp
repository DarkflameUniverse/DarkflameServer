#include "PetControlComponent.h"

#include "Entity.h"
#include "GameMessages.h"
#include "PetComponent.h"
#include "PetMessages.h"
#include "CombatMessages.h"
#include "ScriptMessages.h"
#include "Database.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "DestroyableComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "InventoryComponent.h"
#include "GeneralUtils.h"
#include "dConfig.h"
#include "ePetNotificationType.h"

#include "tinyxml2.h"

PetControlComponent::PetControlComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PetControlComponent::MsgDespawnPet);
	RegisterMsg(&PetControlComponent::MsgGetPetID);
	RegisterMsg(&PetControlComponent::MsgDie);
}

bool PetControlComponent::MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event) {
	if (event.IsFromClient()) return false;
	NotifyActivePet(ePetNotificationType::OWNER_DIED);
	return false;
}

void PetControlComponent::OnOwnerResurrected() {
	NotifyActivePet(ePetNotificationType::OWNER_RESURRECTED);
}

void PetControlComponent::NotifyActivePet(const ePetNotificationType type) const {
	if (m_ActivePet == LWOOBJID_EMPTY || !Game::entityManager->GetEntity(m_ActivePet)) return;
	GameMessages::ClientNotifyPet notify;
	notify.target = m_ActivePet;
	notify.ObjIDSource = m_Parent->GetObjectID();
	notify.iPetNotificationType = static_cast<int32_t>(type);
	notify.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

bool PetControlComponent::MsgDespawnPet(GameMessages::NetGameMsgEvent<GameMessages::DespawnPet>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	auto* const pet = GetActivePet();
	if (!pet) {
		// no pet is out: the client is told it has none
		GameMessages::RegisterPetID msg;
		msg.target = m_Parent->GetObjectID();
		msg.objID = LWOOBJID_EMPTY;
		msg.Send(event.sysAddr);
		return true;
	}

	if (event.msg.bDeletePet) {
		pet->Release();
	} else {
		pet->Deactivate();
	}
	return true;
}

void PetControlComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	m_Pets.clear();
	const auto* const obj = doc.FirstChildElement("obj");
	const auto* const petInventoryElement = obj ? obj->FirstChildElement("pet") : nullptr;
	if (!petInventoryElement) return;

	for (const auto* petElement = petInventoryElement->FirstChildElement(); petElement; petElement = petElement->NextSiblingElement()) {
		LWOOBJID id{};
		LOT lot{};
		int32_t moderationStatus{};

		petElement->QueryAttribute("id", &id);
		petElement->QueryAttribute("l", &lot);
		petElement->QueryAttribute("m", &moderationStatus);
		const char* const name = petElement->Attribute("n");

		DatabasePet databasePet;
		databasePet.lot = lot;
		databasePet.moderationState = moderationStatus;
		databasePet.name = name ? name : "";

		SetDatabasePet(id, databasePet);

		// Pets named before pet_names recorded their LOT get it now that their owner is loaded
		if (id != LWOOBJID_EMPTY && lot > 0) Database::Get()->SetPetLotIfMissing(id, lot);
	}
}

void PetControlComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	auto* const obj = doc.FirstChildElement("obj");
	if (!obj) return;

	auto* petInventoryElement = obj->FirstChildElement("pet");
	if (!petInventoryElement) {
		petInventoryElement = doc.NewElement("pet");
		obj->LinkEndChild(petInventoryElement);
	}

	petInventoryElement->DeleteChildren();

	// The client reads a as its active pet's database ID (LWOPetControlComponent::LoadFromSaveData). The
	// charxml is only read when the player loads, when no pet is out yet (a pet is summoned again after the load and
	// registers itself), so live wrote a="0" on every character (226 live charxmls)
	petInventoryElement->SetAttribute("a", 0);

	for (const auto& [id, pet] : m_Pets) {
		auto* const petElement = doc.NewElement("p");

		petElement->SetAttribute("id", id);
		petElement->SetAttribute("l", pet.lot);
		petElement->SetAttribute("m", pet.moderationState);
		petElement->SetAttribute("n", pet.name.c_str());
		// The taming type: the client sets it to 0 for every pet added (AddPetToPlayer in
		// LWOPetControlComponent::HandleMessage) and live saved 0 for every pet
		petElement->SetAttribute("t", 0);

		petInventoryElement->LinkEndChild(petElement);
	}
}

void PetControlComponent::FixPetIds(InventoryComponent& inventory) {
	// First copy the original ids
	const auto pets = m_Pets;

	// Then clear the pets so we can re-add them with the updated IDs
	m_Pets.clear();
	for (auto& [id, databasePet] : pets) {
		const auto originalID = id;
		const auto newId = GeneralUtils::ClearBit(id, 32); // Persistent bit that didn't exist
		LOG("New ID %llu", newId);
		auto* item = inventory.FindItemBySubKey(originalID);
		if (item) {
			LOG("item subkey %llu", item->GetSubKey());
			item->SetSubKey(newId);
			SetDatabasePet(newId, databasePet);
		}
	}
}

void PetControlComponent::SetDatabasePet(const LWOOBJID id, const DatabasePet& data) {
	m_Pets.insert_or_assign(id, data);
}

const DatabasePet& PetControlComponent::GetDatabasePet(const LWOOBJID id) const {
	const auto it = m_Pets.find(id);
	return it == m_Pets.end() ? DATABASE_PET_INVALID : it->second;
}

bool PetControlComponent::IsPet(const LWOOBJID id) const {
	return m_Pets.contains(id);
}

void PetControlComponent::RemoveDatabasePet(const LWOOBJID id) {
	m_Pets.erase(id);
}

PetComponent* PetControlComponent::GetActivePet() const {
	if (m_ActivePet == LWOOBJID_EMPTY) return nullptr;
	auto* const pet = Game::entityManager->GetEntity(m_ActivePet);
	return pet ? pet->GetComponent<PetComponent>() : nullptr;
}

void PetControlComponent::ClearActivePet(const LWOOBJID petObjectId) {
	if (m_ActivePet == petObjectId) m_ActivePet = LWOOBJID_EMPTY;
}

void PetControlComponent::DespawnPet() {
	auto* const current = GetActivePet();
	if (current) current->Deactivate();
}

void PetControlComponent::SpawnPet(Item* item) {
	auto* const current = GetActivePet();
	if (current) {
		current->Deactivate();
		if (current->GetDatabaseId() == item->GetSubKey()) return;
	}

	// First check if we can summon the pet.  You need 1 imagination to do so.
	auto* const destroyableComponent = m_Parent->GetComponent<DestroyableComponent>();

	if (Game::config->GetValue("pets_take_imagination") == "1" && destroyableComponent && destroyableComponent->GetImagination() <= 0) {
		GameMessages::UseItemRequirementsResponse requirementsResponse;
		requirementsResponse.target = m_Parent->GetObjectID();
		requirementsResponse.eUseResponse = eUseItemResponse::NoImaginationForPet;
		requirementsResponse.SendToClient(m_Parent->GetSystemAddress());
		return;
	}

	EntityInfo info{};
	info.lot = item->GetLot();
	info.pos = m_Parent->GetPosition();
	info.rot = QuatUtils::IDENTITY;
	info.spawnerID = m_Parent->GetObjectID();

	auto* const pet = Game::entityManager->CreateEntity(info);

	auto* const petComponent = pet->GetComponent<PetComponent>();
	if (petComponent) petComponent->Activate(item);

	Game::entityManager->ConstructEntity(pet);
}

bool PetControlComponent::MsgGetPetID(GameMessages::GetPetID& msg) {
	const auto* const pet = GetActivePet();
	msg.objID = pet ? pet->GetParent()->GetObjectID() : LWOOBJID_EMPTY;
	return true;
}
