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
	if (!pet) return false;

	if (event.msg.bDeletePet) {
		pet->Release();
	} else {
		pet->Deactivate();
	}
	return true;
}
