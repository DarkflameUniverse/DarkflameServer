#include "PropertyEditorComponent.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "Logger.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "InventoryComponent.h"
#include "BuildingMessages.h"
#include "dZoneManager.h"

PropertyEditorComponent::PropertyEditorComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PropertyEditorComponent::MsgBuildModeSet);
	RegisterMsg(&PropertyEditorComponent::MsgPropertyEditorBegin);
	RegisterMsg(&PropertyEditorComponent::MsgPropertyEditorEnd);
	RegisterMsg(&PropertyEditorComponent::MsgPropertyContentsFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgPlacePropertyModel);
	RegisterMsg(&PropertyEditorComponent::MsgUpdateModelFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgDeleteModelFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgUpdatePropertyOrModelForFilterCheck);
}

void PropertyEditorComponent::SetBuildMode(const bool buildMode) {
	m_BuildMode = buildMode;

	auto* const controller = Game::zoneManager->GetZoneControlObject();
	if (controller) controller->OnFireEventServerSide(m_Parent, buildMode ? "OnBuildModeEnter" : "OnBuildModeLeave");
}

bool PropertyEditorComponent::InBuildMode(const Entity* const player) {
	const auto* const editor = player ? player->GetComponent<PropertyEditorComponent>() : nullptr;
	return editor && editor->IsBuilding();
}

void PropertyEditorComponent::ConfirmBuildMode(Entity& buildArea, const GameMessages::SetBuildMode& msg) {
	auto confirmedStartPos = msg.startPos;
	if (confirmedStartPos == NiPoint3Constant::ZERO) {
		confirmedStartPos = m_Parent->GetPosition();
	}

	SetBuildMode(msg.start);

	LOG("Sending build mode confirm (%i): (%d) (%i) (%d) (%i) (%llu)", buildArea.GetLOT(), msg.start, msg.distanceType, msg.modePaused, msg.modeValue, msg.playerId);

	GameMessages::SetBuildModeConfirmed confirmed;
	confirmed.target = buildArea.GetObjectID();
	confirmed.start = msg.start;
	confirmed.warnVisitors = !msg.start; // as a live server answered: false going in, true coming out
	confirmed.modePaused = msg.modePaused;
	confirmed.modeValue = msg.modeValue;
	confirmed.playerId = msg.playerId;
	confirmed.startPos = confirmedStartPos;
	// Only the builder: another player building on the same property must not be put in (or out of) build mode
	confirmed.Send(m_Parent->GetSystemAddress());
}

void PropertyEditorComponent::ArrangingDone(Entity& buildArea, const GameMessages::DoneArrangingWithItem& msg, const bool arranging) {
	auto* const inv = m_Parent->GetComponent<InventoryComponent>();
	if (!inv) return;

	// Picking something new to build or arrange (a brick for a new model, a placed model to take apart) starts
	// arranging again; the build area is the subject, as for StartBuildingWithItem. Only a player that is arranging
	// here starts again. Leaving (newSourceType 0) gets no answer, as on live.
	if (arranging && PropertyManagementComponent::Instance() != nullptr && msg.newSourceType != 0) {
		GameMessages::StartArrangingWithItem answer;
		answer.target = m_Parent->GetObjectID();
		answer.firstTime = false;
		answer.buildAreaID = buildArea.GetObjectID();
		answer.buildStartPos = m_Parent->GetPosition();
		answer.sourceBag = msg.newSourceBag;
		answer.sourceID = msg.newSourceID;
		answer.sourceLot = msg.newSourceLot;
		answer.sourceType = msg.newSourceType;
		answer.targetID = msg.newTargetID;
		answer.targetLot = msg.newTargetLot;
		answer.targetPos = msg.newTargetPosition;
		answer.targetType = msg.newTargetType;
		answer.SendToClient(m_Parent->GetSystemAddress());
	}

	LOG("Done Arranging");

	inv->MoveTempModelsToModels();
}

bool PropertyEditorComponent::MsgBuildModeSet(GameMessages::NetGameMsgEvent<GameMessages::BuildModeSet>& event) {
	// The client sends it for its own character
	if (!event.sender || event.sender != m_Parent) {
		LOG("Object %llu of a build mode change is not the player that sent it", m_Parent->GetObjectID());
		return false;
	}
	LOG("Set build mode to (%d) for (%llu)", event.msg.start, m_Parent->GetObjectID());

	SetBuildMode(event.msg.start);
	return true;
}

PropertyManagementComponent* PropertyEditorComponent::PropertyToEdit() const {
	auto* const property = PropertyManagementComponent::Instance();
	return property && property->CanBuild(*m_Parent) ? property : nullptr;
}

bool PropertyEditorComponent::MsgPropertyEditorBegin(GameMessages::NetGameMsgEvent<GameMessages::PropertyEditorBegin>& event) {
	auto* const property = PropertyToEdit(event);
	if (!property) {
		// The owner of an expired property is told why
		if (auto* const expired = PropertyManagementComponent::Instance(); expired && event.SenderIsTarget(m_Parent)) expired->RefuseExpiredEdit(*m_Parent);
		return false;
	}
	property->OnStartBuilding(*m_Parent);

	auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl) zoneControl->OnZonePropertyEditBegin();
	return true;
}

bool PropertyEditorComponent::MsgPropertyEditorEnd(GameMessages::NetGameMsgEvent<GameMessages::PropertyEditorEnd>& event) {
	// A builder who lost the right to build was already taken out of build mode (UpdateBuildRights)
	auto* const property = PropertyToEdit(event);
	if (!property) return false;
	property->OnFinishBuilding(*m_Parent);

	auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl) zoneControl->OnZonePropertyEditEnd();
	return true;
}

bool PropertyEditorComponent::MsgPropertyContentsFromClient(GameMessages::NetGameMsgEvent<GameMessages::PropertyContentsFromClient>& event) {
	auto* const property = PropertyToEdit(event);
	if (!property) return false;

	const auto& models = property->GetModels();
	GameMessages::GetModelsOnProperty modelsOnProperty;
	modelsOnProperty.target = m_Parent->GetObjectID();
	modelsOnProperty.models = { models.begin(), models.end() };
	LOG("Sending property models to (%llu) (%d)", modelsOnProperty.target, true);
	modelsOnProperty.Send(UNASSIGNED_SYSTEM_ADDRESS);
	return true;
}

bool PropertyEditorComponent::MsgPlacePropertyModel(GameMessages::NetGameMsgEvent<GameMessages::PlacePropertyModel>& event) {
	if (!PropertyToEdit(event)) return false;
	// The client sends this with no model and then places the model with UpdateModelFromClient (live capture);
	// there is nothing to do here.
	LOG_DEBUG("PlacePropertyModel (%llu) from %llu", event.msg.modelID, m_Parent->GetObjectID());
	return true;
}

bool PropertyEditorComponent::MsgUpdateModelFromClient(GameMessages::NetGameMsgEvent<GameMessages::UpdateModelFromClient>& event) {
	// The model comes from the builder's inventory
	auto* const property = PropertyToEdit(event);
	if (!property) return false;
	property->UpdateModelPosition(*m_Parent, event.msg.modelID, event.msg.position, event.msg.rotation);
	return true;
}

bool PropertyEditorComponent::MsgDeleteModelFromClient(GameMessages::NetGameMsgEvent<GameMessages::DeleteModelFromClient>& event) {
	auto* const property = PropertyToEdit(event);
	if (!property) return false;
	property->DeleteModel(*m_Parent, event.msg.modelID, event.msg.reason);
	return true;
}

bool PropertyEditorComponent::MsgUpdatePropertyOrModelForFilterCheck(GameMessages::NetGameMsgEvent<GameMessages::UpdatePropertyOrModelForFilterCheck>& event) {
	auto* const property = PropertyManagementComponent::Instance();
	// A model's name and description (the property editor's model info window,
	// LWOPropertyEditorComponent::OnUpdateModelDescription) aren't stored yet; they must not rename the property
	if (!property || !event.SenderIsTarget(m_Parent) || !event.msg.isProperty) return false;
	return property->OnUpdatePropertyDetails(*m_Parent, event.msg.newName, event.msg.newDescription);
}
