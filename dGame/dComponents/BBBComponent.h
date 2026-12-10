#ifndef BBBCOMPONENT_H
#define BBBCOMPONENT_H

#include "BitStream.h"
#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"
#include "GameMessages.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <string>

struct ObjectLoadState;

namespace GameMessages {
	struct FetchModelMetadataRequest;
	struct FetchModelMetadataResponse;
	struct BBBLoadItemRequest;
	struct BBBSaveRequest;
	struct SetBBBAutosave;
	struct ActivateBrickMode;
}

/**
 * The BBB component (76), as the client's LWOBBBComponent: DoObjectPreLoad gives every character one (and the registry
 * any object listing it). It sends whether there is a metadata source item, then the item's ID.
 *
 * On a player it runs the player's brick by brick building (docs/BuildWorkflow.md). While they build, MODELS_IN_BBB
 * holds the models they opened (their original items) and BRICKS_IN_BBB the bricks they took out of their backpack;
 * the client's quick save is kept in the database. A save turns the build into new models on the property and uses up
 * the originals. Anything else that ends a build (leaving without saving, a disconnect or a crash) goes through
 * RecoverUnfinishedBuild: the last quick save is rebuilt into models, or the originals go back to MODELS, so a model
 * is never lost. The rules with no game state (BrickByBrick) are shared with the property and trading.
 */
class BBBComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::BBB;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	BBBComponent(Entity* parent, const int32_t componentID);

	// What the client asks of its brick by brick building, for the player's own models and bricks. Only the player that
	// sent a message is heard, and it is the player it is addressed to.
	bool MsgFetchModelMetadataRequest(GameMessages::NetGameMsgEvent<GameMessages::FetchModelMetadataRequest>& event);
	bool MsgBBBLoadItemRequest(GameMessages::NetGameMsgEvent<GameMessages::BBBLoadItemRequest>& event);
	bool MsgBBBSaveRequest(GameMessages::NetGameMsgEvent<GameMessages::BBBSaveRequest>& event);
	bool MsgSetBBBAutosave(GameMessages::NetGameMsgEvent<GameMessages::SetBBBAutosave>& event);
	bool MsgActivateBrickMode(GameMessages::NetGameMsgEvent<GameMessages::ActivateBrickMode>& event);

	// FetchModelMetadataRequest: fills in the UG data (and, for a brick built model, the blueprint data) of the model
	// ugId: one of the player's model items (its subkey), else a model placed on any property. Neither: both left out.
	void FillModelMetadata(LWOOBJID ugId, GameMessages::FetchModelMetadataResponse& response) const;

	// BBBLoadItemRequest: moves the model item from MODELS to MODELS_IN_BBB keeping its object id (as live did).
	// Returns the id in MODELS_IN_BBB, or LWOOBJID_EMPTY when the player has no such model.
	LWOOBJID LoadModel(LWOOBJID itemId);

	// BBBSaveRequest
	void Save(LWOOBJID localId, const std::string& sd0);

	// SetBBBAutosave: the client's quick save
	void Autosave(const std::string& sd0);

	// UnUseBBBModel: a model the player opened goes back where it came from (the import tool's undo, or a model that
	// could not be loaded). With a world transform it goes back on the property there, otherwise to MODELS.
	void ReturnModel(LWOOBJID itemId, bool hasWorldTransform, const NiPoint3& position, const NiQuaternion& rotation);

	// ActivateBrickMode leaving brick mode
	void EndSession();

	// PlayerLoaded: a build left over from before (a disconnect or a crash)
	void OnPlayerLoaded();

	// Resolves a build that ended without a save; returns how many models were rebuilt from the autosave
	uint32_t RecoverUnfinishedBuild();

	// LWOBBBComponent::Deserialize
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override {
		outBitStream.Write(m_MetadataSourceItem != LWOOBJID_EMPTY);
		if (m_MetadataSourceItem != LWOOBJID_EMPTY) outBitStream.Write(m_MetadataSourceItem);
	}

	void SetMetadataSourceItem(const LWOOBJID item) { m_MetadataSourceItem = item; }

private:
	LWOOBJID m_MetadataSourceItem = LWOOBJID_EMPTY;
};

#endif // BBBCOMPONENT_H
