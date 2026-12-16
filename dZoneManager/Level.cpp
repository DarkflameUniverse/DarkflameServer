#include "Game.h"
#include "Level.h"
#include "FeatureGatingRules.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "BinaryIO.h"
#include "Logger.h"
#include "Spawner.h"
#include "dZoneManager.h"
#include "GeneralUtils.h"
#include "Entity.h"
#include "EntityManager.h"
#include "CDFeatureGatingTable.h"
#include "CDClientManager.h"
#include "AssetManager.h"
#include "LevelFile.h"
#include "ZoneFileLog.h"
#include "ClientVersion.h"
#include "PhysicsComponent.h"
#include "dConfig.h"
#include <ranges>
#include <stdexcept>

Level::Level(Zone* parentZone, const std::string& filepath, int32_t sceneID) {
	m_ParentZone = parentZone;
	m_SceneID = sceneID;

	auto stream = Game::assetManager->GetFile(filepath.c_str());

	if (!stream) {
		LOG("Failed to load %s", filepath.c_str());
		return;
	}
	ZoneFileLog::RecordAsset(Game::assetManager, ZoneFileLog::eKind::SCENE, filepath, stream);
	
	// The file itself is read by LevelFile (dCommon), which the dashboard uses too
	LevelFile levelFile;
	try {
		levelFile.Read(stream);
	} catch (const std::runtime_error&) {
		// The client reads past the end of such a file; what was read before it is kept
		LOG("%s ends early; loading the %zu objects read before its end", filepath.c_str(), levelFile.objects.size());
	}
	for (const auto& [id, chunkHeader] : levelFile.chunkHeaders) {
		Header header;
		static_cast<LevelFile::ChunkHeader&>(header) = chunkHeader;
		m_ChunkHeaders.insert(std::make_pair(id, header));
	}
	// An older scene file's spawn point replaces the zone's; a player start marker in its objects still moves it
	if (m_ParentZone && m_ParentZone->UseLevelSpawnpoint(levelFile.lighting)) {
		const auto& spawn = m_ParentZone->GetSpawnPos();
		LOG("Zone %i spawns at %f %f %f, from %s", m_ParentZone->GetZoneID().GetMapID(), spawn.x, spawn.y, spawn.z, filepath.c_str());
	}
	LoadSceneObjects(levelFile.objects);
}

void Level::MakeSpawner(const SceneObject& obj, int32_t sceneID) {
	SpawnerInfo spawnInfo = SpawnerInfo();
	spawnInfo.scene = sceneID;
	SpawnerNode* node = new SpawnerNode();
	spawnInfo.templateID = obj.lot;
	spawnInfo.spawnerID = obj.id;
	spawnInfo.templateScale = obj.scale;
	node->position = obj.position;
	node->rotation = obj.rotation;
	node->config = obj.settings;
	spawnInfo.nodes.push_back(node);
	for (const auto& data : obj.settings.values | std::views::values) {
		if (!data) continue;
		if (data->GetKey() == u"spawntemplate") {
			spawnInfo.templateID = GeneralUtils::TryParse(data->GetValueAsString(), 0);
		}

		if (data->GetKey() == u"spawner_node_id") {
			node->nodeID = GeneralUtils::TryParse(data->GetValueAsString(), 0u);
		}

		if (data->GetKey() == u"spawner_name") {
			spawnInfo.name = data->GetValueAsString();
		}

		if (data->GetKey() == u"max_to_spawn") {
			spawnInfo.maxToSpawn = GeneralUtils::TryParse(data->GetValueAsString(), 0);
		}

		if (data->GetKey() == u"spawner_active_on_load") {
			spawnInfo.activeOnLoad = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}

		if (data->GetKey() == u"active_on_load") {
			spawnInfo.activeOnLoad = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}

		if (data->GetKey() == u"respawn") {
			if (data->GetValueType() == eLDFType::LDF_TYPE_FLOAT) // Floats are in seconds
			{
				spawnInfo.respawnTime = GeneralUtils::TryParse(data->GetValueAsString(), 0.0f);
			} else if (data->GetValueType() == eLDFType::LDF_TYPE_U32) // Ints are in ms
			{
				spawnInfo.respawnTime = GeneralUtils::TryParse(data->GetValueAsString(), 0) / 1000;
			}
		}
		if (data->GetKey() == u"spawnsGroupOnSmash") {
			spawnInfo.spawnsOnSmash = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}
		if (data->GetKey() == u"spawnNetNameForSpawnGroupOnSmash") {
			spawnInfo.spawnOnSmashGroupName = data->GetValueAsString();
		}
		if (data->GetKey() == u"groupID") { // Load object groups
			spawnInfo.groups = GeneralUtils::SplitString(data->GetValueAsString(), ';');
			if (spawnInfo.groups.back().empty()) spawnInfo.groups.erase(spawnInfo.groups.end() - 1);
		}
		if (data->GetKey() == u"no_auto_spawn") {
			spawnInfo.noAutoSpawn = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}
		if (data->GetKey() == u"no_timed_spawn") {
			spawnInfo.noTimedSpawn = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}
		if (data->GetKey() == u"spawnActivator") {
			spawnInfo.spawnActivator = GeneralUtils::TryParse(data->GetValueAsString(), false);
		}
	}

	Game::zoneManager->MakeSpawner(spawnInfo);
}

void Level::LoadSceneObjects(const std::vector<SceneObject>& objects) {
	CDFeatureGatingTable* featureGatingTable = CDClientManager::GetTable<CDFeatureGatingTable>();

	CDFeatureGating gating;
	gating.major =
		GeneralUtils::TryParse<int32_t>(Game::config->GetValue("version_major")).value_or(ClientVersion::major);
	gating.current =
		GeneralUtils::TryParse<int32_t>(Game::config->GetValue("version_current")).value_or(ClientVersion::current);
	gating.minor =
		GeneralUtils::TryParse<int32_t>(Game::config->GetValue("version_minor")).value_or(ClientVersion::minor);

	// The events the server announces (event_1..event_8 in the login response)
	std::vector<std::string> events;
	for (const auto* const key : { "event_1", "event_2", "event_3", "event_4", "event_5", "event_6", "event_7", "event_8" }) events.push_back(Game::config->GetValue(key));
	const auto enabled = [&](const std::string_view name) {
		for (const auto& event : events) {
			if (!event.empty() && event == name) return true;
		}
		gating.featureName = std::string(name);
		return featureGatingTable->FeatureUnlocked(gating);
	};
	const auto featureVersion = [&](const std::string_view name) -> std::optional<FeatureGatingRules::Version> {
		for (const auto& row : featureGatingTable->Query([name](const CDFeatureGating& entry) { return entry.featureName == name; })) {
			return FeatureGatingRules::Version{ row.major, row.current, row.minor };
		}
		return std::nullopt;
	};

	const auto zoneControlObject = Game::zoneManager->GetZoneControlObject();
	DluAssert(zoneControlObject != nullptr);
	for (const auto& obj : objects) {
		//This is a little bit of a bodge, but because the alpha client (HF) doesn't store the
		//spawn position / rotation like the later versions do, we need to check the LOT for the spawn pos & set it.
		if (obj.lot == LOT_MARKER_PLAYER_START) {
			Game::zoneManager->GetZoneMut()->SetSpawnPos(obj.position);
			Game::zoneManager->GetZoneMut()->SetSpawnRot(obj.rotation);
		}

		// We should never have more than 1 zone control object, and the client never loads a scene object of LOT 1 (the
		// player; ReadLvlObjectData)
		bool skipLoadingObject = obj.lot == zoneControlObject->GetLOT() || obj.lot == 1;
		FeatureGatingRules::Config gatingConfig;
		for (const auto& data : obj.settings | std::views::values) {
			if (!data) continue;
			const auto& key = data->GetKey();
			if (key == u"gatingOnFeature") gatingConfig.onFeature = data->GetValueAsString();
			else if (key == u"gatingOffFeature") gatingConfig.offFeature = data->GetValueAsString();
			else if (key == u"gatingEvents") {
				gatingConfig.events = data->GetValueAsString();
				gatingConfig.hasEvents = true;
			} else if (key == u"gatingEventsOn") gatingConfig.eventsOn = GeneralUtils::TryParse(data->GetValueAsString(), false);
			else if (key == u"gatingMajorReleaseID") {
				gatingConfig.hasLegacy = true;
				if (data->GetValueType() == LDF_TYPE_S32) gatingConfig.majorRelease = static_cast<LDFData<int32_t>*>(data.get())->GetValue();
			} else if (key == u"gatingValidInternal" || key == u"gatingGameReleaseID" || key == u"gatingHolidayEventID") gatingConfig.hasLegacy = true;
			// A client only object is not made on the server
			else if (key == u"loadOnClientOnly") skipLoadingObject |= GeneralUtils::TryParse(data->GetValueAsString(), false);
		}
		if (!skipLoadingObject && !FeatureGatingRules::Passes(gatingConfig, enabled, featureVersion)) skipLoadingObject = true;

		if (skipLoadingObject) {
			continue;
		}

		// The client never loads a carver_only object (and live never sent one), but it still carves the AI navmesh:
		// keep it as a wall the server's movers can't walk through, without an object
		if (obj.lot != 176 && PhysicsComponent::IsCarverOnly(obj.settings)) {
			PhysicsComponent::AddLevelMovementBlocker(obj.id, obj.lot, obj.settings, obj.position, obj.rotation, obj.scale);
			continue;
		}

		if (obj.lot == 176) { //Spawner
			MakeSpawner(obj, m_SceneID);
		} else { //Regular object
			EntityInfo info;
			info.spawnerID = 0;
			info.id = obj.id;
			info.lot = obj.lot;
			info.pos = obj.position;
			info.rot = obj.rotation;
			info.settings = obj.settings;
			// The client drops the legacy gating keys once it has checked them
			for (const auto* const key : { u"gatingValidInternal", u"gatingMajorReleaseID", u"gatingGameReleaseID", u"gatingHolidayEventID" }) info.settings.Erase(key);
			info.scale = obj.scale;
			info.scene = m_SceneID;
			info.sceneObject = true;
			Game::entityManager->CreateEntity(info);
		}
	}
}
