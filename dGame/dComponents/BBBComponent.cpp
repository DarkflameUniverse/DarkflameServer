#include "BBBComponent.h"

#include "AssetManager.h"
#include "BrickBounds.h"
#include "BrickByBrick.h"
#include "BuildingMessages.h"
#include "CDBrickIDTableTable.h"
#include "CDClientManager.h"
#include "Character.h"
#include "ClientPackets.h"
#include "DashboardNotify.h"
#include "Database.h"
#include "dConfig.h"
#include "eBlueprintSaveResponseType.h"
#include "EconomyLedger.h"
#include "eInventoryType.h"
#include "eLootSourceType.h"
#include "Entity.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Inventory.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"
#include "Item.h"
#include "Logger.h"
#include "Lxfml.h"
#include "ObjectIDManager.h"
#include "ObjectLoadState.h"
#include "PropertyManagementComponent.h"
#include "PropertyMessages.h"
#include "Sd0.h"
#include "UgcKeys.h"
#include "UgcManifest.h"
#include "User.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <ranges>
#include <sstream>
#include <unordered_map>

namespace {
	// Every item in one inventory, copied so the inventory can change while going through them
	std::vector<Item*> ItemsIn(InventoryComponent& inventory, const eInventoryType type) {
		std::vector<Item*> items;
		auto* bag = inventory.GetInventory(type);
		if (!bag) return items;
		for (auto* item : bag->GetItems() | std::views::values) items.push_back(item);
		return items;
	}

	std::vector<LWOOBJID> IdsIn(InventoryComponent& inventory, const eInventoryType type) {
		std::vector<LWOOBJID> ids;
		for (const auto* item : ItemsIn(inventory, type)) ids.push_back(item->GetId());
		return ids;
	}

	// Moves one unique item (a model) to another of the player's inventories keeping its object id, as a live server
	// did for BBBLoadItemRequest: RemoveItemFromInventory for the old place, AddItemToInventoryClientSync for the new.
	LWOOBJID MoveKeepingId(InventoryComponent& inventory, Item* item, const eInventoryType to) {
		if (!item) return LWOOBJID_EMPTY;
		const auto from = item->GetInventory()->GetType();
		if (from == to) return item->GetId();

		const auto id = item->GetId();
		const auto lot = item->GetLot();
		const auto count = item->GetCount();
		const auto subKey = item->GetSubKey();
		const auto bound = item->GetBound();
		const LwoNameValue config = item->GetConfig();

		EconomyLedger::ScopedItemTransfer moving;
		if (item->IsEquipped()) item->UnEquip();
		item->SetCount(0, false, false, false, eLootSourceType::RELOCATE);
		const auto received = inventory.ReceiveItem(id, lot, count, eLootSourceType::RELOCATE, config, subKey, bound,
			{ .inventory = to, .showFlyingLoot = false, .sourceInventory = from });
		return received.id;
	}

	// Bricks the player took into brick by brick building: used up by the model (as live did) when bbb_consume_bricks
	// is 1, otherwise back to the backpack (DLU's choice: building does not cost bricks).
	void SettleBricks(InventoryComponent& inventory, const bool usedByModel) {
		const bool consume = usedByModel && Game::config && Game::config->GetValue("bbb_consume_bricks") == "1";
		for (auto* item : ItemsIn(inventory, eInventoryType::BRICKS_IN_BBB)) {
			if (consume) {
				item->SetCount(0, false, false, false, eLootSourceType::INVENTORY);
			} else {
				inventory.MoveItemToInventory(item, eInventoryType::BRICKS, item->GetCount(), false);
			}
		}
	}

	struct SavedModel {
		LWOOBJID modelId{};
		LWOOBJID blueprintId{};
		NiPoint3 center{};
		std::string sd0{}; // the model's own sd0 compressed LXFML
	};

	// More separate models than one build is ever split into; a save that splits into more is not stored
	constexpr size_t MAX_MODELS_PER_BUILD = 1000;

	// Splits a build into its models and stores each as a new ugc row (is_optimized 0: the UGC server makes its mesh
	// and icon). Every save makes new blueprint ids: the client caches blueprints by id. Nothing is stored when the
	// build can't be read or split; a database error is passed on.
	std::vector<SavedModel> StoreModels(Entity& player, const std::string& sd0Data, const std::string& debugName) {
		std::vector<SavedModel> saved;
		auto* character = player.GetCharacter();
		if (!character || !character->GetParentUser()) return saved;

		std::istringstream sd0Stream(sd0Data);
		Sd0 sd0(sd0Stream);
		const auto lxfml = sd0.GetAsStringUncompressed();
		if (lxfml.empty()) {
			LOG("The brick by brick build %s of %llu has no LXFML that can be read", debugName.c_str(), player.GetObjectID());
			return saved;
		}

		// Each model is placed by its bricks' boxes, from the client's brickdb (read on the first save, then kept)
		const auto parts = Lxfml::Split(lxfml, NiPoint3Constant::ZERO, BrickBounds::Get(Game::assetManager));
		if (parts.empty() || parts.size() > MAX_MODELS_PER_BUILD) {
			LOG("The brick by brick build %s of %llu splits into %zu models, not storing it", debugName.c_str(), player.GetObjectID(), parts.size());
			return saved;
		}

		if (Game::config && Game::config->GetValue("save_lxfmls") == "1") {
			std::ofstream outFile("debug_lxfml_uncompressed_" + debugName + ".lxfml");
			outFile << lxfml;
		}

		// Keep the save as the client sent it before splitting it; every model made from it points back to it
		const auto accountId = character->GetParentUser()->GetAccountID();
		const LWOOBJID unsplitId = ObjectIDManager::GetPersistentID();
		std::stringstream unsplitData(sd0Data);
		Database::Get()->InsertUnsplitUgcModel(unsplitData, unsplitId, accountId, character->GetID());

		// A quiet period before the UGC server makes the models (ugc_debounce_seconds, sharedconfig.ini): a model
		// the owner keeps editing isn't made for every save (docs/UgcServer.md)
		const auto debounce = Game::config ? GeneralUtils::TryParse<int64_t>(Game::config->GetValue("ugc_debounce_seconds")).value_or(120) : 120;
		const auto processAfter = UgcDebounce::ProcessAfter(std::time(nullptr), debounce);
		for (const auto& part : parts) {
			const auto [modelId, blueprintId] = ObjectIDManager::GetNewModelIDs();
			Sd0 model = sd0;
			model.FromData(reinterpret_cast<const uint8_t*>(part.lxfml.data()), part.lxfml.size());
			auto stream = model.GetAsStream();
			Database::Get()->InsertNewUgcModel(stream, blueprintId, accountId, character->GetID(), processAfter, unsplitId);

			auto& entry = saved.emplace_back();
			entry.modelId = modelId;
			entry.blueprintId = blueprintId;
			entry.center = part.center;
			for (const auto& chunk : model.GetAsVector()) entry.sd0.append(reinterpret_cast<const char*>(chunk.data()), chunk.size());
		}
		return saved;
	}

	// A config value as text (empty when missing)
	std::string ConfigText(const LwoNameValue& config, const std::u16string& key) {
		const auto it = config.find(key);
		if (it == config.end() || !it->second) return "";
		return it->second->GetValueAsString();
	}

	// A brick's LOT by its LEGO design id (BrickIDTable); 0 when the design has no item
	LOT BrickLot(const uint32_t designId) {
		static std::unordered_map<uint32_t, LOT> lots;
		if (lots.empty()) {
			for (const auto& entry : CDClientManager::GetTable<CDBrickIDTableTable>()->Query([](const CDBrickIDTable&) { return true; })) {
				lots.try_emplace(entry.LEGOBrickID, static_cast<LOT>(entry.NDObjectID));
			}
		}
		const auto it = lots.find(designId);
		return it == lots.end() ? 0 : it->second;
	}

	// The blueprint data of a stored brick built model (its ugc row); false when there is no such row
	bool FillBlueprintMetadata(const LWOOBJID blueprintId, GameMessages::BlueprintMetadata& data) {
		auto model = Database::Get()->GetUgcModel(blueprintId);
		if (!model) return false;

		data.blueprintID = blueprintId;
		Sd0 sd0(model->lxfmlData);
		const auto contents = Lxfml::ReadContents(sd0.GetAsStringUncompressed());
		std::vector<LOT> lots;
		for (const auto designId : contents.designIds) {
			const auto lot = BrickLot(designId);
			if (lot != 0) lots.push_back(lot);
		}
		data.brickListColonDelim = BrickByBrick::BrickList(lots);
		data.numberOfBricks = static_cast<int32_t>(contents.designIds.size());
		data.modelBoxMins = contents.boxMin;
		data.modelBoxMaxs = contents.boxMax;
		return true;
	}
}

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
	FillModelMetadata(request.ugID, response);
	response.Send(event.sysAddr);
	return true;
}

bool BBBComponent::MsgBBBLoadItemRequest(GameMessages::NetGameMsgEvent<GameMessages::BBBLoadItemRequest>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	const auto itemID = event.msg.itemID;
	const auto movedId = LoadModel(itemID);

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
	Save(event.msg.localID, event.msg.lxfmlDataCompressed);
	return true;
}

bool BBBComponent::MsgSetBBBAutosave(GameMessages::NetGameMsgEvent<GameMessages::SetBBBAutosave>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	Autosave(event.msg.lxfmlDataCompressed);
	return true;
}

bool BBBComponent::MsgActivateBrickMode(GameMessages::NetGameMsgEvent<GameMessages::ActivateBrickMode>& event) {
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	if (!event.msg.enterFlag) EndSession();
	return true;
}

LWOOBJID BBBComponent::LoadModel(const LWOOBJID itemId) {
	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	if (!inventory) return LWOOBJID_EMPTY;

	auto* item = inventory->FindItemById(itemId);
	if (!item) {
		LOG("Player %llu opened model item %llu in brick by brick, but has no such item", m_Parent->GetObjectID(), itemId);
		return LWOOBJID_EMPTY;
	}

	const auto type = item->GetInventory()->GetType();
	if (type == eInventoryType::MODELS_IN_BBB) return itemId;
	if (type != eInventoryType::MODELS) {
		LOG("Player %llu opened item %llu from inventory %i in brick by brick", m_Parent->GetObjectID(), itemId, type);
		return LWOOBJID_EMPTY;
	}

	return MoveKeepingId(*inventory, item, eInventoryType::MODELS_IN_BBB);
}

void BBBComponent::Save(const LWOOBJID localId, const std::string& sd0Data) {
	ClientPackets::BlueprintSaveResponse response;
	response.localId = localId;

	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	auto* property = PropertyManagementComponent::Instance();
	// Brick by brick building happens on a property the player can build on; the build becomes models placed there
	if (!inventory || !property || !property->CanBuild(*m_Parent)) {
		LOG("Player %llu saved a brick by brick model but can't build on this property", m_Parent->GetObjectID());
		response.reasonCode = eBlueprintSaveResponseType::PlacementFailed;
		response.Send(m_Parent->GetSystemAddress());
		return;
	}

	std::vector<SavedModel> models;
	try {
		models = StoreModels(*m_Parent, sd0Data, std::to_string(localId));
	} catch (const std::exception& ex) {
		LOG("Couldn't store the brick by brick model %llu of %llu: %s", localId, m_Parent->GetObjectID(), ex.what());
		models.clear();
	}
	if (models.empty()) {
		// BBB_COULD_NOT_GENERATE_MODEL; the client keeps the build
		response.reasonCode = eBlueprintSaveResponseType::ModelGenerationFailed;
		response.Send(m_Parent->GetSystemAddress());
		return;
	}
	LOG_DEBUG("Split into %zu models", models.size());

	// As live: the bricks are settled, then the response, then the models that were opened are gone
	SettleBricks(*inventory, true);

	response.reasonCode = eBlueprintSaveResponseType::EverythingWorked;
	for (const auto& model : models) {
		auto& responseModel = response.models.emplace_back();
		responseModel.blueprintId = model.blueprintId;
		responseModel.data = model.sd0;
	}
	response.Send(m_Parent->GetSystemAddress());
	// The client builds the models from it: the switch to their served meshes waits for that (UgcManifest)
	for (const auto& model : models) UgcManifest::OnLxfmlSent(m_Parent->GetSystemAddress(), model.blueprintId);

	for (auto* item : ItemsIn(*inventory, eInventoryType::MODELS_IN_BBB)) {
		item->SetCount(0, false, false, false, eLootSourceType::INVENTORY);
	}
	Database::Get()->DeleteBbbAutosave(m_Parent->GetObjectID());

	for (const auto& model : models) {
		LwoNameValue config;
		config.Insert<LWOOBJID>(u"blueprintid", model.blueprintId);
		property->SpawnModel(BrickByBrick::MODEL_OBJECT_LOT, model.modelId, model.center, QuatUtils::IDENTITY, config, m_Parent->GetObjectID());
	}
	property->Save();
	DashboardNotify::Changed("properties", property->GetId());

	GameMessages::RequeryPropertyModels requery;
	requery.target = m_Parent->GetObjectID();
	requery.SendToClient(m_Parent->GetSystemAddress());
}

void BBBComponent::Autosave(const std::string& sd0) {
	if (BrickByBrick::IsEmptyModel(sd0)) {
		Database::Get()->DeleteBbbAutosave(m_Parent->GetObjectID());
		return;
	}

	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	IBbbAutosave::Info info;
	info.lxfml = sd0;
	if (inventory) info.sourceItems = IdsIn(*inventory, eInventoryType::MODELS_IN_BBB);
	info.updatedAt = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	Database::Get()->SetBbbAutosave(m_Parent->GetObjectID(), info);
}

void BBBComponent::ReturnModel(const LWOOBJID itemId, const bool hasWorldTransform, const NiPoint3& position, const NiQuaternion& rotation) {
	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	if (inventory) {
		auto* item = inventory->FindItemById(itemId);
		if (item && item->GetInventory()->GetType() == eInventoryType::MODELS_IN_BBB) {
			auto* property = PropertyManagementComponent::Instance();
			if (hasWorldTransform && property && property->CanBuild(*m_Parent)) {
				property->PlaceModelFromItem(*m_Parent, *item, position, rotation);
				property->SendModelsOnProperty();
			} else {
				MoveKeepingId(*inventory, item, eInventoryType::MODELS);
			}
		} else {
			LOG("Player %llu returned model item %llu, which is not in their brick by brick inventory", m_Parent->GetObjectID(), itemId);
		}
	}

	// The autosave must not use up a model the player has back
	auto autosave = Database::Get()->GetBbbAutosave(m_Parent->GetObjectID());
	if (autosave && std::erase(autosave->sourceItems, itemId) != 0) Database::Get()->SetBbbAutosave(m_Parent->GetObjectID(), *autosave);

	if (hasWorldTransform) {
		// The client waits in its saving state after sending this (BBBManager::SendUnUseBBBModel); any
		// response with the local id it expects (none pending: 0) ends it. A code other than EverythingWorked keeps
		// the build the player is working on (EverythingWorked would clear it and leave brick mode).
		ClientPackets::BlueprintSaveResponse response;
		response.localId = LWOOBJID_EMPTY;
		response.reasonCode = eBlueprintSaveResponseType::PlacementFailed;
		response.Send(m_Parent->GetSystemAddress());
	}
}

void BBBComponent::EndSession() {
	RecoverUnfinishedBuild();
}

void BBBComponent::OnPlayerLoaded() {
	RecoverUnfinishedBuild();
}

uint32_t BBBComponent::RecoverUnfinishedBuild() {
	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	if (!inventory) return 0;

	const auto autosave = Database::Get()->GetBbbAutosave(m_Parent->GetObjectID());
	auto recovery = BrickByBrick::PlanRecovery(IdsIn(*inventory, eInventoryType::MODELS_IN_BBB), autosave);
	const bool hadBricks = !ItemsIn(*inventory, eInventoryType::BRICKS_IN_BBB).empty();
	const bool held = autosave && autosave->heldAt != 0;
	if ((!autosave || held) && recovery.giveBack.empty() && !hadBricks) return 0;

	uint32_t rebuilt = 0;
	bool hold = false;
	if (recovery.rebuild) {
		std::vector<SavedModel> models;
		try {
			models = StoreModels(*m_Parent, autosave->lxfml, "autosave_" + std::to_string(m_Parent->GetObjectID()));
		} catch (const std::exception& ex) {
			LOG("Couldn't store the brick by brick autosave of %llu: %s", m_Parent->GetObjectID(), ex.what());
			models.clear();
		}
		// An autosave that makes no model is kept as it is (held) and not tried again: the build's models go back
		hold = models.empty();
		for (const auto& model : models) {
			inventory->ReceiveItem(LWOOBJID_EMPTY, BrickByBrick::MODEL_ITEM_LOT, 1, eLootSourceType::INVENTORY, BrickByBrick::ModelItemConfig(model.blueprintId, model.modelId), model.modelId, false,
				{ .inventory = eInventoryType::MODELS, .showFlyingLoot = false });
			rebuilt++;
		}
	}

	if (rebuilt > 0) {
		// The rebuilt models replace the ones that were open when the autosave was made (they may already be back in
		// MODELS after a reload)
		for (const auto id : recovery.consume) {
			auto* item = inventory->FindItemById(id);
			if (item) item->SetCount(0, false, false, false, eLootSourceType::INVENTORY);
		}
	} else {
		for (const auto id : recovery.consume) {
			if (std::ranges::find(recovery.giveBack, id) == recovery.giveBack.end()) recovery.giveBack.push_back(id);
		}
	}

	for (const auto id : recovery.giveBack) {
		auto* item = inventory->FindItemById(id);
		if (item && item->GetInventory()->GetType() == eInventoryType::MODELS_IN_BBB) MoveKeepingId(*inventory, item, eInventoryType::MODELS);
	}

	SettleBricks(*inventory, rebuilt > 0);
	if (hold) {
		LOG("Holding the brick by brick autosave of %llu: it made no model, so it is kept and not rebuilt again", m_Parent->GetObjectID());
		Database::Get()->HoldBbbAutosave(m_Parent->GetObjectID(), static_cast<int64_t>(std::time(nullptr)));
	} else if (autosave && !held) {
		Database::Get()->DeleteBbbAutosave(m_Parent->GetObjectID());
	}

	LOG("Recovered the brick by brick build of %llu: %u models rebuilt, %zu models given back", m_Parent->GetObjectID(), rebuilt, recovery.giveBack.size());
	if (rebuilt > 0) {
		GameMessages::RebuildBBBAutosaveMsg message;
		message.target = m_Parent->GetObjectID();
		message.count = static_cast<int32_t>(rebuilt);
		message.SendToClient(m_Parent->GetSystemAddress());
	}
	return rebuilt;
}

void BBBComponent::FillModelMetadata(const LWOOBJID ugId, GameMessages::FetchModelMetadataResponse& response) const {
	if (ugId == LWOOBJID_EMPTY) return;

	bool found = false;
	LWOOBJID blueprintId = LWOOBJID_EMPTY;
	std::string behaviors;
	std::u16string name;
	std::u16string description;

	// One of the player's model items: a brick built model keeps its UGID as the item's subkey
	auto* inventory = m_Parent->GetComponent<InventoryComponent>();
	if (inventory) {
		for (auto* bag : inventory->GetInventories() | std::views::values) {
			for (const auto* item : bag->GetItems() | std::views::values) {
				if (item->GetSubKey() != ugId) continue;
				const auto& config = item->GetConfig();
				blueprintId = BrickByBrick::ConfigObjectId(config, u"blueprintid");
				behaviors = ConfigText(config, u"userModelBehaviors");
				name = GeneralUtils::UTF8ToUTF16(ConfigText(config, u"userModelName"));
				description = GeneralUtils::UTF8ToUTF16(ConfigText(config, u"userModelDesc"));
				found = true;
				break;
			}
			if (found) break;
		}
	}

	// A model placed on a property (this one or one the player visits)
	if (!found) {
		const auto model = Database::Get()->GetModel(ugId);
		if (model) {
			found = true;
			blueprintId = model->ugcId;
			for (size_t i = 0; i < model->behaviors.size(); i++) {
				if (i != 0) behaviors += ',';
				behaviors += std::to_string(model->behaviors[i]);
			}
		}
	}
	if (!found) {
		LOG_DEBUG("Player %llu asked for the metadata of model %llu, which is neither theirs nor placed", m_Parent->GetObjectID(), ugId);
		return;
	}

	auto& ug = response.ugData;
	response.bHasUGData = true;
	ug.userModelID = ugId;
	ug.userModelName = name;
	ug.userModelDesc = description;
	ug.userModelBehaviors = BrickByBrick::BehaviorIds(behaviors);

	// A premade model (no blueprint) has no owner or blueprint data, as live sent it
	if (blueprintId == LWOOBJID_EMPTY) return;
	ug.blueprintID = blueprintId;
	const auto owner = Database::Get()->GetUgcProcessInfo(blueprintId);
	if (owner) {
		ug.owningPlayerID = owner->characterId;
		ug.owningPlayerName = GeneralUtils::UTF8ToUTF16(owner->characterName);
		const auto character = Database::Get()->GetCharacterInfo(owner->characterId);
		if (character) ug.accountID = character->accountId;
	}
	response.bHasBPData = FillBlueprintMetadata(blueprintId, response.bpData);
}
