#include "PropertyEditorComponent.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "Logger.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"

PropertyEditorComponent::PropertyEditorComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PropertyEditorComponent::MsgPropertyEditorBegin);
	RegisterMsg(&PropertyEditorComponent::MsgPropertyEditorEnd);
	RegisterMsg(&PropertyEditorComponent::MsgPropertyContentsFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgPlacePropertyModel);
	RegisterMsg(&PropertyEditorComponent::MsgUpdateModelFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgDeleteModelFromClient);
	RegisterMsg(&PropertyEditorComponent::MsgUpdatePropertyOrModelForFilterCheck);
}

PropertyManagementComponent* PropertyEditorComponent::PropertyToEdit() const {
	auto* const property = PropertyManagementComponent::Instance();
	return property && property->CanBuild(*m_Parent) ? property : nullptr;
}

bool PropertyEditorComponent::MsgPropertyEditorBegin(GameMessages::NetGameMsgEvent<GameMessages::PropertyEditorBegin>& event) {
	auto* const property = PropertyToEdit(event);
	if (!property) return false;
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
