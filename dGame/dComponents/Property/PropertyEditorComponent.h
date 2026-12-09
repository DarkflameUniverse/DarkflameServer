#ifndef PROPERTYEDITORCOMPONENT_H
#define PROPERTYEDITORCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct PropertyEditorBegin;
	struct PropertyEditorEnd;
	struct PropertyContentsFromClient;
	struct PlacePropertyModel;
	struct UpdateModelFromClient;
	struct DeleteModelFromClient;
	struct UpdatePropertyOrModelForFilterCheck;
}

class PropertyManagementComponent;

/**
 * The player's property editor (95), as the client's: only the player the client controls has one (the client adds it
 * with the player's other own components, not from the registry). A client edits the property it stands on through
 * messages addressed to its player; this takes them for the property of the world, and only when the player that sent
 * one is the player it names and may build there (PropertyManagementComponent::CanBuild). Nothing of it is sent in a
 * construction.
 */
class PropertyEditorComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROPERTY_EDITOR;

	PropertyEditorComponent(Entity* parent, const int32_t componentID);

	// The player starts or stops editing the property
	bool MsgPropertyEditorBegin(GameMessages::NetGameMsgEvent<GameMessages::PropertyEditorBegin>& event);
	bool MsgPropertyEditorEnd(GameMessages::NetGameMsgEvent<GameMessages::PropertyEditorEnd>& event);

	// The editor asks for every model on the property
	bool MsgPropertyContentsFromClient(GameMessages::NetGameMsgEvent<GameMessages::PropertyContentsFromClient>& event);

	// The editor puts a model down (it sends PlacePropertyModel and then places it with UpdateModelFromClient, live), moves
	// or places it, or takes it off the property
	bool MsgPlacePropertyModel(GameMessages::NetGameMsgEvent<GameMessages::PlacePropertyModel>& event);
	bool MsgUpdateModelFromClient(GameMessages::NetGameMsgEvent<GameMessages::UpdateModelFromClient>& event);
	bool MsgDeleteModelFromClient(GameMessages::NetGameMsgEvent<GameMessages::DeleteModelFromClient>& event);

	// The player named or described the property: only the owner may. The client addresses it to its player.
	bool MsgUpdatePropertyOrModelForFilterCheck(GameMessages::NetGameMsgEvent<GameMessages::UpdatePropertyOrModelForFilterCheck>& event);

	/**
	 * The property of this world when the player may build on it and a client's message came from this player, else
	 * nullptr. Server-internal sends only need the player to build.
	 */
	template<typename Msg>
	PropertyManagementComponent* PropertyToEdit(const GameMessages::NetGameMsgEvent<Msg>& event) const {
		return event.SenderIsTarget(m_Parent) ? PropertyToEdit() : nullptr;
	}

private:
	PropertyManagementComponent* PropertyToEdit() const;
};

#endif // PROPERTYEDITORCOMPONENT_H
