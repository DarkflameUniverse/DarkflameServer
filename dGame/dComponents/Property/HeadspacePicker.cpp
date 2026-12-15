#include "HeadspacePicker.h"

#include "Amf3.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Database.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "PropertyEntranceComponent.h"
#include "PropertyTemplateRules.h"
#include "PropertyVendorComponent.h"
#include "dZoneManager.h"

#include <algorithm>

namespace {
	// The window's slot keys: HomeSpace01_Name, HomeSpace01_mapID, ...
	std::string SlotKey(const size_t slot, const std::string_view field) {
		std::string key = "HomeSpace0";
		key += std::to_string(slot + 1);
		key += '_';
		key += field;
		return key;
	}

	std::vector<const CDPropertyTemplate*> HeadspaceTemplates(const std::vector<CDPropertyTemplate>& templates) {
		std::vector<const CDPropertyTemplate*> headspaces;
		for (const auto& row : templates) {
			if (PropertyTemplateRules::IsHeadspace(row.type)) headspaces.push_back(&row);
		}
		std::ranges::sort(headspaces, {}, &CDPropertyTemplate::id);
		return headspaces;
	}
}

std::vector<LWOMAPID> HeadspacePicker::ChooseMaps(const std::vector<CDPropertyTemplate>& templates, const LWOMAPID first, const std::function<bool(LWOMAPID)>& accessible) {
	std::vector<LWOMAPID> all;
	for (const auto* const row : HeadspaceTemplates(templates)) {
		const auto map = static_cast<LWOMAPID>(row->mapID);
		if (std::ranges::find(all, map) != all.end() || !accessible(map)) continue;
		all.push_back(map);
	}

	std::vector<LWOMAPID> maps;
	if (std::ranges::find(all, first) != all.end()) maps.push_back(first);
	for (const auto map : all) {
		if (maps.size() >= SlotCount) break;
		if (map != first) maps.push_back(map);
	}
	return maps;
}

std::vector<LWOMAPID> HeadspacePicker::Maps(const LWOMAPID first) {
	const auto& templates = CDClientManager::GetTable<CDPropertyTemplateTable>()->GetEntries();
	return ChooseMaps(templates, first, [](const LWOMAPID map) {
		return Game::zoneManager && Game::zoneManager->CheckIfAccessibleZone(map);
	});
}

std::vector<LWOMAPID> HeadspacePicker::AllMaps() {
	std::vector<LWOMAPID> maps;
	for (const auto* const row : HeadspaceTemplates(CDClientManager::GetTable<CDPropertyTemplateTable>()->GetEntries())) {
		const auto map = static_cast<LWOMAPID>(row->mapID);
		if (std::ranges::find(maps, map) == maps.end()) maps.push_back(map);
	}
	return maps;
}

std::string HeadspacePicker::SlotName(const LWOMAPID map) {
	return "%[ZoneTable_" + std::to_string(map) + "_DisplayDescription]";
}

GameMessages::UIMessageServerToSingleClient HeadspacePicker::MakeStart(const LWOOBJID player, const std::vector<LWOMAPID>& maps) {
	GameMessages::UIMessageServerToSingleClient msg;
	msg.target = player;
	msg.strMessageName = StartMessage;
	for (size_t slot = 0; slot < maps.size() && slot < SlotCount; slot++) {
		msg.args.Insert<std::string>(SlotKey(slot, "Name"), SlotName(maps[slot]));
		msg.args.Insert<std::string>(SlotKey(slot, "mapID"), std::to_string(maps[slot]));
	}
	return msg;
}

bool HeadspacePicker::IsAnswer(const GameMessages::MessageBoxRespond& msg) {
	return msg.identifier == AnswerIdentifier;
}

std::optional<LWOMAPID> HeadspacePicker::ChosenMap(const GameMessages::MessageBoxRespond& msg, const std::vector<LWOMAPID>& offered) {
	if (!IsAnswer(msg) || msg.iButton != OkButton) return std::nullopt;
	const auto map = GeneralUtils::TryParse<LWOMAPID>(GeneralUtils::UTF16ToWTF8(msg.userData));
	if (!map || std::ranges::find(offered, *map) == offered.end()) return std::nullopt;
	return map;
}

bool HeadspacePicker::OwnsHeadspace(const LWOCLONEID cloneId) {
	return std::ranges::any_of(AllMaps(), [cloneId](const LWOMAPID map) {
		return Database::Get()->GetPropertyInfo(map, cloneId).has_value();
	});
}

bool HeadspacePicker::Show(Entity& player, const Entity& source, const LWOMAPID first) {
	auto* const characterComponent = player.GetComponent<CharacterComponent>();
	if (!characterComponent) return false;
	const auto maps = Maps(first);
	if (maps.empty()) return false;

	characterComponent->SetHeadspacePicker(source.GetObjectID(), maps);
	MakeStart(player.GetObjectID(), maps).SendToClient(player.GetSystemAddress());
	return true;
}

void HeadspacePicker::Answer(Entity& player, const LWOOBJID source, const std::optional<LWOMAPID> chosen) {
	auto* const sourceEntity = Game::entityManager->GetEntity(source);
	if (!sourceEntity) return;
	LOG("Player %llu answered the Headspace picker of %llu: %s", player.GetObjectID(), source, chosen ? std::to_string(*chosen).c_str() : "cancel");

	if (auto* const entrance = sourceEntity->GetComponent<PropertyEntranceComponent>()) {
		entrance->OnHeadspacePicked(player, chosen);
	} else if (auto* const vendor = sourceEntity->GetComponent<PropertyVendorComponent>()) {
		vendor->OnHeadspacePicked(player, chosen);
	}
}
