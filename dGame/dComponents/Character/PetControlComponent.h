#ifndef PETCONTROLCOMPONENT_H
#define PETCONTROLCOMPONENT_H

#include "Component.h"
#include "DatabasePet.h"
#include "eReplicaComponentType.h"

#include <unordered_map>

class InventoryComponent;
class PetComponent;
class Item;

namespace GameMessages {
	struct DespawnPet;
	struct GetPetID;
	struct Die;
}

enum class ePetNotificationType : int32_t;

namespace tinyxml2 {
	class XMLDocument;
}

/**
 * The player's pet control (34), as the client's: only the player the client controls has one (the client adds it with
 * the player's other own components, not from the registry). It is where the client's pet buttons and the pet's
 * despawn are addressed. The pet itself is the PetComponent of the pet that is out for the player. Nothing of it is sent
 * in a construction. It holds the player's pets (each tamed pet by its pet ID, the sub key of its item) and saves them in
 * the <pet> section of the character, as the client's LoadFromSaveData reads it.
 */
class PetControlComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PET_CONTROL;

	PetControlComponent(Entity* parent, const int32_t componentID);

	// The player sends their pet away (bDeletePet: for good, else back to the inventory). Only a client's own player's
	// pet that is out is affected.
	bool MsgDespawnPet(GameMessages::NetGameMsgEvent<GameMessages::DespawnPet>& event);

	// The pet that is out for the player, LWOOBJID_EMPTY when none is
	bool MsgGetPetID(GameMessages::GetPetID& msg);

	// <pet a> and each pet's <p id l t n m>. A save without <pet> has no pets.
	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;

	// <pet a="0"> with every pet's <p id l m n t="0">, as live wrote it
	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	// Stores (or replaces) a pet's name, moderation state and LOT
	void SetDatabasePet(LWOOBJID id, const DatabasePet& data);

	// The pet's saved data; DATABASE_PET_INVALID (LOT_NULL) when the player has no such pet
	const DatabasePet& GetDatabasePet(LWOOBJID id) const;

	// Whether the player has this pet
	bool IsPet(LWOOBJID id) const;

	// The pet is gone for good (released)
	void RemoveDatabasePet(LWOOBJID id);

	std::unordered_map<LWOOBJID, DatabasePet>& GetPetsMut() { return m_Pets; }
	const std::unordered_map<LWOOBJID, DatabasePet>& GetPets() const { return m_Pets; }

	// The pet that is out for the player, nullptr when none is (or it is gone)
	PetComponent* GetActivePet() const;

	// The pet that came out for the player
	void SetActivePet(LWOOBJID petObjectId) { m_ActivePet = petObjectId; }

	// The pet went away; a pet that is no longer the one out changes nothing
	void ClearActivePet(LWOOBJID petObjectId);

	// Character version migration: pets saved with the persistent bit in their id lose it, in the pet list and in the
	// sub key of their item. A pet whose item is not found is not kept.
	void FixPetIds(InventoryComponent& inventory);

	// Sends the pet that is out back to the inventory, if one is
	void DespawnPet();

	// The player came back to life: the pet that is out is shown again on every client
	void OnOwnerResurrected();

	// Summons the pet of the item (the pet that is out goes back first; the same pet's item only sends it back)
	void SpawnPet(Item* item);

private:
	// The player died: the pet that is out is hidden on every client
	bool MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event);

	// Live's ClientNotifyPet from the pet that is out, to every client (the only ones in the captures: 1 and 11, next to
	// the owner's Die and Resurrect)
	void NotifyActivePet(ePetNotificationType type) const;

	// The object ID of the pet that is out
	LWOOBJID m_ActivePet = LWOOBJID_EMPTY;

	// The player's pets by pet ID
	std::unordered_map<LWOOBJID, DatabasePet> m_Pets;
};

#endif // PETCONTROLCOMPONENT_H
