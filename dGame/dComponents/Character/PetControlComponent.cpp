#include "PetControlComponent.h"

#include "Entity.h"
#include "GameMessages.h"
#include "PetComponent.h"
#include "PetMessages.h"

PetControlComponent::PetControlComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PetControlComponent::MsgDespawnPet);
}

bool PetControlComponent::MsgDespawnPet(GameMessages::NetGameMsgEvent<GameMessages::DespawnPet>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	auto* const pet = PetComponent::GetActivePet(m_Parent->GetObjectID());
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
