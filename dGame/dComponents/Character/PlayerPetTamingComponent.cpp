#include "PlayerPetTamingComponent.h"

#include "Entity.h"
#include "GameMessages.h"
#include "PetComponent.h"
#include "PetMessages.h"

PlayerPetTamingComponent::PlayerPetTamingComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PlayerPetTamingComponent::MsgPetTamingTryBuild);
	RegisterMsg(&PlayerPetTamingComponent::MsgNotifyTamingBuildSuccess);
	RegisterMsg(&PlayerPetTamingComponent::MsgRequestSetPetName);
	RegisterMsg(&PlayerPetTamingComponent::MsgStartServerPetMinigameTimer);
	RegisterMsg(&PlayerPetTamingComponent::MsgClientExitTamingMinigame);
}

template<typename Msg>
PetComponent* PlayerPetTamingComponent::TamingPet(const GameMessages::NetGameMsgEvent<Msg>& event) const {
	if (!event.SenderIsTarget(m_Parent)) return nullptr;
	return PetComponent::GetTamingPet(m_Parent->GetObjectID());
}

bool PlayerPetTamingComponent::MsgPetTamingTryBuild(GameMessages::NetGameMsgEvent<GameMessages::PetTamingTryBuild>& event) {
	auto* const pet = TamingPet(event);
	if (!pet) return false;
	pet->TryBuild(event.msg.bricks.size(), event.msg.clientFailed);
	return true;
}

bool PlayerPetTamingComponent::MsgNotifyTamingBuildSuccess(GameMessages::NetGameMsgEvent<GameMessages::NotifyTamingBuildSuccess>& event) {
	auto* const pet = TamingPet(event);
	if (!pet) return false;
	pet->NotifyTamingBuildSuccess(event.msg.buildPosition);
	return true;
}

bool PlayerPetTamingComponent::MsgRequestSetPetName(GameMessages::NetGameMsgEvent<GameMessages::RequestSetPetName>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// The pet being tamed (naming comes with the end of the taming), else the pet that is out
	auto* pet = PetComponent::GetTamingPet(m_Parent->GetObjectID());
	if (!pet) pet = PetComponent::GetActivePet(m_Parent->GetObjectID());
	if (!pet) return false;
	pet->RequestSetPetName(event.msg.name);
	return true;
}

bool PlayerPetTamingComponent::MsgStartServerPetMinigameTimer(GameMessages::NetGameMsgEvent<GameMessages::StartServerPetMinigameTimer>& event) {
	auto* const pet = TamingPet(event);
	if (!pet) return false;
	pet->StartTimer();
	return true;
}

bool PlayerPetTamingComponent::MsgClientExitTamingMinigame(GameMessages::NetGameMsgEvent<GameMessages::ClientExitTamingMinigame>& event) {
	auto* const pet = TamingPet(event);
	if (!pet) return false;
	pet->ClientExitTamingMinigame(event.msg.bVoluntaryExit);
	return true;
}
