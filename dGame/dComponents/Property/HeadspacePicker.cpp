#include "HeadspacePicker.h"

#include "Amf3.h"
#include "AssetManager.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "CDZoneTableTable.h"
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
#include "ZoneFile.h"
#include "dZoneManager.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <stdexcept>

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

std::optional<std::string> HeadspacePicker::PropertyPathName(const ZoneFile& zone, const std::string_view pathName) {
	for (const auto& path : zone.paths) {
		if (path.pathType != PathType::Property || path.pathName != pathName) continue;
		if (path.property.displayName.empty()) return std::nullopt;
		return path.property.displayName;
	}
	return std::nullopt;
}

std::string HeadspacePicker::SlotName(const LWOMAPID map, const std::optional<std::string>& pathName) {
	if (pathName) return *pathName;
	return "%[ZoneTable_" + std::to_string(map) + "_DisplayDescription]";
}

std::string HeadspacePicker::SlotName(const LWOMAPID map) {
	static std::map<LWOMAPID, std::optional<std::string>> pathNames;
	const auto cached = pathNames.find(map);
	if (cached != pathNames.end()) return SlotName(map, cached->second);

	std::optional<std::string> pathName;
	const auto* const zoneRow = CDZoneTableTable::Query(map);
	if (zoneRow && Game::assetManager) {
		// As the world finds a map's file (Zone::GetFilePathForZoneID)
		auto file = "maps/" + zoneRow->zoneName;
		std::ranges::transform(file, file.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
		std::ranges::replace(file, '\\', '/');
		auto stream = Game::assetManager->GetFile(file);
		if (stream) {
			try {
				ZoneFile zone;
				zone.Read(stream);
				const auto spawnName = CDClientManager::GetTable<CDPropertyTemplateTable>()->GetByMapID(map).spawnName;
				pathName = PropertyPathName(zone, spawnName);
			} catch (const std::runtime_error& error) {
				LOG("Headspace %u: its zone file %s could not be read for its name: %s", map, file.c_str(), error.what());
			}
		}
	}
	pathNames.emplace(map, pathName);
	return SlotName(map, pathName);
}

GameMessages::UIMessageServerToSingleClient HeadspacePicker::MakeStart(const LWOOBJID player, const std::vector<LWOMAPID>& maps, const std::function<std::string(LWOMAPID)>& name) {
	GameMessages::UIMessageServerToSingleClient msg;
	msg.target = player;
	msg.strMessageName = StartMessage;
	for (size_t slot = 0; slot < maps.size() && slot < SlotCount; slot++) {
		msg.args.Insert<std::string>(SlotKey(slot, "Name"), name(maps[slot]));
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

	if (auto* const entrance = sourceEntity->GetComponent<PropertyEntranceComponent>()) entrance->OnHeadspacePicked(player, chosen);
}
