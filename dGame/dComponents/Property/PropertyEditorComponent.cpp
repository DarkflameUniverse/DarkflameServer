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
