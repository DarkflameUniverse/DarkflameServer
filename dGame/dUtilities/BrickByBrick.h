#ifndef BRICKBYBRICK_H
#define BRICKBYBRICK_H

#include "dCommonVars.h"
#include "IBbbAutosave.h"
#include "LDFFormat.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Entity;

namespace GameMessages {
	struct MoveInventoryBatch;
}

// The rules and constants of brick by brick building and the model items it works on, as the 1.10.64 client expects
// them (docs/BuildWorkflow.md). They hold no game state; the player's building session is its BBBComponent, and the
// property and trading use the same rules.
namespace BrickByBrick {
	// A brick built model as an item (in MODELS, VAULT_MODELS or MODELS_IN_BBB)
	constexpr LOT MODEL_ITEM_LOT = 6662;
	// A brick built model placed in the world
	constexpr LOT MODEL_OBJECT_LOT = 14;

	// DeleteModelFromClient's reason
	enum class eDeleteReason : int32_t {
		PICKING_MODEL_UP = 0,           // into MODELS, equipped to carry it
		RETURNING_MODEL_TO_INVENTORY,   // into MODELS
		BREAKING_MODEL_APART,           // into MODELS; the client then opens it with BBBLoadItemRequest
	};

	// PlaceModelResponse's response
	constexpr int32_t PLACE_MODEL_OUT_OF_BOUNDS = 12; // the client's "placement bounds" refusal
	constexpr int32_t PLACE_MODEL_PLACED = 14;
	constexpr int32_t PLACE_MODEL_REMOVED = 16;

	// Whether a SetBBBAutosave / BBBSaveRequest payload holds no model: nothing, or only the sd0 header the client sends
	// to clear its autosave
	bool IsEmptyModel(std::string_view sd0);

	// What taking a model off the property does with it
	struct ModelRemoval {
		bool equip{};            // the player carries it
		bool notifyPostDelete{}; // HandleUGCEquipPostDeleteBasedOnEditMode tells the client which item it became
	};
	ModelRemoval PlanModelRemoval(int32_t reason);

	// What ending a build without a save does
	struct Recovery {
		bool rebuild{};                  // the autosave is rebuilt into models
		std::vector<LWOOBJID> consume;   // originals the rebuilt models replace (only once a model was rebuilt)
		std::vector<LWOOBJID> giveBack;  // MODELS_IN_BBB items that go back to MODELS
	};
	Recovery PlanRecovery(const std::vector<LWOOBJID>& modelsInBbb, const std::optional<IBbbAutosave::Info>& autosave);

	// The config of a brick built model item (6662) and of its placed object (14)
	LwoNameValue ModelItemConfig(LWOOBJID blueprintId, LWOOBJID userModelId, const std::string& behaviors = "");

	// An object id kept in a config (blueprintid, userModelID), or LWOOBJID_EMPTY
	LWOOBJID ConfigObjectId(const LwoNameValue& config, const std::u16string& key);

	// A model's behavior ids from its userModelBehaviors config ("id,id,id,id,id"): always 5, missing ones 0 (live
	// always sent 5 in FetchModelMetadataResponse)
	std::vector<LWOOBJID> BehaviorIds(std::string_view behaviors);

	// BlueprintMetadata's brick list: every brick's LOT followed by ':' ("66:" for one 1x4 plate), as live sent it
	std::u16string BrickList(const std::vector<LOT>& brickLots);

	// MoveInventoryBatch between BRICKS and BRICKS_IN_BBB
	void MoveBricks(Entity& player, const GameMessages::MoveInventoryBatch& move);

	// Whether an inventory bag saved as a BBB bag loads into the normal one (MODELS_IN_BBB -> MODELS,
	// BRICKS_IN_BBB -> BRICKS): a build never survives a reload, its items do.
	uint32_t InventoryToLoadInto(uint32_t savedType);
};

#endif //!BRICKBYBRICK_H
