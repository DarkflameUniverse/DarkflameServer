#include "BBBComponent.h"

#include "BrickByBrick.h"
#include "BuildingMessages.h"
#include "ClientPackets.h"
#include "Entity.h"
#include "ObjectLoadState.h"

void BBBComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	// DoObjectPreLoad gives a character (LOT 1) one with id 0; any other object the registry's
	const auto id = entity.GetLOT() == 1 ? 0 : state.GetComponentID(eReplicaComponentType::BBB, -1);
	if (id > -1) entity.AddComponent<BBBComponent>(id);
}

BBBComponent::BBBComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&BBBComponent::MsgFetchModelMetadataRequest);
	RegisterMsg(&BBBComponent::MsgBBBLoadItemRequest);
	RegisterMsg(&BBBComponent::MsgBBBSaveRequest);
	RegisterMsg(&BBBComponent::MsgSetBBBAutosave);
	RegisterMsg(&BBBComponent::MsgActivateBrickMode);
}

bool BBBComponent::MsgFetchModelMetadataRequest(GameMessages::NetGameMsgEvent<GameMessages::FetchModelMetadataRequest>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	const auto& request = event.msg;
	GameMessages::FetchModelMetadataResponse response;
	response.target = m_Parent->GetObjectID();
	response.ugID = request.ugID;
	response.objectID = request.objectID;
	response.requestorID = request.requestorID;
	response.context = request.context;
	// Looked up among the sender's own models and the placed ones
	BrickByBrick::FillModelMetadata(*m_Parent, request.ugID, response);
	response.Send(event.sysAddr);
	return true;
}

bool BBBComponent::MsgBBBLoadItemRequest(GameMessages::NetGameMsgEvent<GameMessages::BBBLoadItemRequest>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	const auto itemID = event.msg.itemID;
	const auto movedId = BrickByBrick::LoadModel(*m_Parent, itemID);

	// A live server answered with the same id: the item keeps it in MODELS_IN_BBB. Without the model the client
	// shows BBB_ERROR_LOADING_BLUEPRINT and drops the load.
	ClientPackets::BlueprintLoadItemResponse response;
	response.success = movedId != LWOOBJID_EMPTY;
	response.itemId = itemID;
	response.destItemId = movedId != LWOOBJID_EMPTY ? movedId : itemID;
	response.Send(event.sysAddr);
	return true;
}

bool BBBComponent::MsgBBBSaveRequest(GameMessages::NetGameMsgEvent<GameMessages::BBBSaveRequest>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	BrickByBrick::Save(*m_Parent, event.msg.localID, event.msg.lxfmlDataCompressed);
	return true;
}

bool BBBComponent::MsgSetBBBAutosave(GameMessages::NetGameMsgEvent<GameMessages::SetBBBAutosave>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	BrickByBrick::Autosave(*m_Parent, event.msg.lxfmlDataCompressed);
	return true;
}

bool BBBComponent::MsgActivateBrickMode(GameMessages::NetGameMsgEvent<GameMessages::ActivateBrickMode>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	if (!event.msg.enterFlag) BrickByBrick::EndSession(*m_Parent);
	return true;
}
