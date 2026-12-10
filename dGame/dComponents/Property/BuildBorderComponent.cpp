#include "BuildBorderComponent.h"
#include "PropertyEditorComponent.h"
#include "ObjectMessages.h"

#include "EntityManager.h"
#include "GameMessages.h"
#include "BuildingMessages.h"
#include "Entity.h"
#include "Game.h"
#include "Logger.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "PropertyManagementComponent.h"

namespace {
	// Every build border there is, so a player leaving can be taken off all of them
	std::set<BuildBorderComponent*> g_Borders;
}

BuildBorderComponent::BuildBorderComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	g_Borders.insert(this);
	RegisterMsg(&BuildBorderComponent::OnRequestUse);
	RegisterMsg(&BuildBorderComponent::MsgDoneArrangingWithItem);
}

BuildBorderComponent::~BuildBorderComponent() {
	// The sessions go with the border
	g_Borders.erase(this);
}

void BuildBorderComponent::OnPlayerRemoved(const Entity& player) {
	for (auto* const border : g_Borders) border->RemoveUser(player);
}

bool BuildBorderComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	if (originator->GetCharacter()) {
		const auto& entities = Game::entityManager->GetEntitiesInGroup("PropertyPlaque");

		auto buildArea = m_Parent->GetObjectID();

		if (!entities.empty()) {
			buildArea = entities[0]->GetObjectID();

			LOG("Using PropertyPlaque");
		}

		auto* inventoryComponent = originator->GetComponent<InventoryComponent>();

		if (inventoryComponent == nullptr) {
			return true;
		}

		auto* thinkingHat = inventoryComponent->FindItemByLot(6086);

		if (thinkingHat == nullptr) {
			return true;
		}

		inventoryComponent->PushEquippedItems();
		AddUser(*originator);

		LOG("Starting with %llu", buildArea);

		if (PropertyManagementComponent::Instance() != nullptr) {
			GameMessages::StartArrangingWithItem arranging;
			arranging.target = originator->GetObjectID();
			arranging.firstTime = true;
			arranging.buildAreaID = buildArea;
			arranging.buildStartPos = originator->GetPosition();
			arranging.sourceBag = 0;
			arranging.sourceID = thinkingHat->GetId();
			arranging.sourceLot = thinkingHat->GetLot();
			arranging.sourceType = 4;
			arranging.targetID = 0;
			arranging.targetLot = -1;
			arranging.targetPos = NiPoint3Constant::ZERO;
			arranging.targetType = 0;
			arranging.SendToClient(originator->GetSystemAddress());
		} else {
			GameMessages::StartArrangingWithItem arranging;
			arranging.target = originator->GetObjectID();
			arranging.firstTime = true;
			arranging.buildAreaID = buildArea;
			arranging.buildStartPos = originator->GetPosition();
			arranging.SendToClient(originator->GetSystemAddress());
		}

		InventoryComponent* inv = m_Parent->GetComponent<InventoryComponent>();
		if (!inv) return true;
		inv->PushEquippedItems(); // technically this is supposed to happen automatically... but it doesnt? so just keep this here
	}
	return true;
}

bool BuildBorderComponent::MsgDoneArrangingWithItem(GameMessages::NetGameMsgEvent<GameMessages::DoneArrangingWithItem>& event) {
	// The player that sent it, for their own items
	auto* const player = event.sender;
	if (!player) return false;
	if (auto* const editor = player->GetComponent<PropertyEditorComponent>()) editor->ArrangingDone(*m_Parent, event.msg, HasUser(*player));
	if (event.msg.newSourceType == 0) RemoveUser(*player);
	return true;
}
