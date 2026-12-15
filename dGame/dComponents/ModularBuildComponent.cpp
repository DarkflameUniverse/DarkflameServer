#include "ModularBuildComponent.h"

#include "ObjectMessages.h"
#include "PropertyBounds.h"

#include <glm/gtc/quaternion.hpp>

#include "BuildBorderComponent.h"
#include "PropertyEditorComponent.h"
#include "BuildingMessages.h"
#include "CDClientManager.h"
#include "CDModularBuildComponentTable.h"
#include "Database.h"
#include "Entity.h"
#include "Character.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "Logger.h"
#include "MissionComponent.h"
#include "ObjectIDManager.h"
#include "ScriptComponent.h"
#include "dServer.h"
#include "eInventoryType.h"
#include "eLootSourceType.h"
#include "eMissionTaskType.h"
#include "eRacingTaskParam.h"
#include "eReplicaComponentType.h"

ModularBuildComponent::ModularBuildComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&ModularBuildComponent::MsgModularBuildFinish);
	RegisterMsg(&ModularBuildComponent::MsgSetBuildMode);
	RegisterMsg(&ModularBuildComponent::MsgCheckWithinBounds);
}

void ModularBuildComponent::LoadDataFromTemplate() {
	if (m_ComponentID <= 0) return;
	const auto* const build = CDClientManager::GetTable<CDModularBuildComponentTable>()->GetByID(static_cast<uint32_t>(m_ComponentID));
	if (build) m_Border = build->border;
}

bool ModularBuildComponent::MsgCheckWithinBounds(GameMessages::CheckWithinBounds& msg) {
	// The point in object space
	const auto local = (msg.point - m_Parent->GetPosition()).RotateByQuaternion(glm::inverse(m_Parent->GetRotation()));
	msg.bInBounds = PropertyBounds::PointInPolygonXZ(local, m_Border, &msg.fDistance);
	msg.altMessage = BOUNDARY_MESSAGE;
	return true;
}

bool ModularBuildComponent::MsgModularBuildFinish(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildFinish>& event) {
	// The player that sent it, building here: the border they used
	Entity* const character = event.sender;
	if (!character) return false;
	const auto* const border = m_Parent->GetComponent<BuildBorderComponent>();
	if (!border || !border->HasUser(*character)) return false;
	InventoryComponent* inv = static_cast<InventoryComponent*>(character->GetComponent(eReplicaComponentType::INVENTORY));
	if (!inv) return false;

	const auto count = event.msg.modules.size(); // 3 for rockets, 7 for cars

	// Ends the modular build on the client
	const auto finishBuilding = [&]() {
		GameMessages::FinishArrangingWithItem finish;
		finish.target = character->GetObjectID();
		finish.buildAreaID = m_Parent->GetObjectID();
		finish.SendToClient(character->GetSystemAddress());

		GameMessages::ModularBuildEnd end; // i dont know if this does anything but DLUv2 did it
		end.target = character->GetObjectID();
		end.SendToClient(character->GetSystemAddress());
	};

	auto* temp = inv->GetInventory(TEMP_MODELS);
	std::vector<LOT> modList;
	// The build this many parts make (3: a rocket, 7: a car), from ModularBuildComponent
	const auto build = CDClientManager::GetTable<CDModularBuildComponentTable>()->GetByNumberOfParts(static_cast<uint32_t>(count));
	auto& oldPartList = character->GetVar<std::string>(u"currentModifiedBuild");
	bool everyPieceSwapped = !oldPartList.empty(); // If the player didn't put a build in initially, then they should not get this achievement.
	if (count >= 3 && count < 8) {
		std::u16string modulesString;

		for (uint32_t k = 0; k < count; k++) {
			const auto mod = event.msg.modules[k];
			modList.push_back(mod);
			auto modToStr = GeneralUtils::to_u16string(static_cast<uint32_t>(mod));
			modulesString += u"1:" + (modToStr);
			if (k + 1 != count) modulesString += u"+";

			bool hasItem = false;
			if (temp->GetLotCount(mod) > 0) {
				hasItem = inv->RemoveItem(mod, 1, TEMP_MODELS);
			} else {
				hasItem = inv->RemoveItem(mod, 1, eInventoryType::ALL);
			}

			if (!hasItem) {
				LOG("Player (%llu) attempted to finish a modular build without having all the required parts.", character->GetObjectID());
				finishBuilding(); // kick them from modular build
				return true;
			}

			// Doing this check for 1 singular mission that needs to know when you've swapped every part out during a car modular build.
			// Every build has the same root part (the car's chassis), so it is not checked
			if (!build || mod != build->rootPartExampleLOT) {
				if (oldPartList.find(GeneralUtils::UTF16ToWTF8(modToStr)) != std::string::npos) everyPieceSwapped = false;

			}
		}

		LOG("Build finished");
		finishBuilding(); // kick them from modular build

		LwoNameValue config;
		config.Insert(u"assemblyPartLOTs", modulesString);

		LWOOBJID newID = ObjectIDManager::GetPersistentID();

		if (build) {
			inv->AddItem(build->createdLOT, 1, eLootSourceType::QUICKBUILD, eInventoryType::MODELS, config, LWOOBJID_EMPTY, true, false, newID);
		}

		auto* pCharacter = character->GetCharacter();
		if (pCharacter) {
			Database::Get()->InsertUgcBuild(GeneralUtils::UTF16ToWTF8(modulesString), newID, pCharacter->GetID());
		} else {
			LOG("The builder %llu has no character, so build %llu is not recorded", character->GetObjectID(), newID);
		}

		auto* missionComponent = character->GetComponent<MissionComponent>();

		if (m_Parent->GetLOT() != 9980 || Game::server->GetZoneID() != 1200) {
			if (missionComponent != nullptr) {
				missionComponent->Progress(eMissionTaskType::SCRIPT, m_Parent->GetLOT(), m_Parent->GetObjectID());
				if (count >= 7 && everyPieceSwapped) missionComponent->Progress(eMissionTaskType::RACING, LWOOBJID_EMPTY, static_cast<LWOOBJID>(eRacingTaskParam::MODULAR_BUILDING));
			}
		}

		m_Parent->GetScript()->OnModularBuildExit(m_Parent, character, count >= 3, modList);

		// Move remaining temp models back to models
		std::vector<Item*> items;

		for (const auto& pair : temp->GetItems()) {
			items.push_back(pair.second);
		}

		for (auto* item : items) {
			inv->MoveItemToInventory(item, eInventoryType::MODELS, item->GetCount(), false);
		}
	}
	return true;
}

bool ModularBuildComponent::MsgSetBuildMode(GameMessages::NetGameMsgEvent<GameMessages::SetBuildMode>& event) {
	// A player sets their own build mode
	auto* const player = event.sender;
	auto* const editor = player ? player->GetComponent<PropertyEditorComponent>() : nullptr;
	if (!editor || player->GetObjectID() != event.msg.playerId) {
		LOG("Player %llu of a build mode change is not the player that sent it", event.msg.playerId);
		return false;
	}
	// Going in needs the border's start; going out is always possible
	const auto* const border = m_Parent->GetComponent<BuildBorderComponent>();
	if (event.msg.start && (!border || !border->HasUser(*player))) return false;

	editor->ConfirmBuildMode(*m_Parent, event.msg);
	return true;
}
