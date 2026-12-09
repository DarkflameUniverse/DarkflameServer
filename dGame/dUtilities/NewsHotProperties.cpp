#include "NewsHotProperties.h"

#include "CDClientManager.h"
#include "CDPropertyEntranceComponentTable.h"
#include "CDPropertyTemplateTable.h"
#include "Database.h"
#include "GeneralUtils.h"
#include "HotPropertySlots.h"
#include "Logger.h"

namespace {
	using HotPropertyInfo = NewsHotProperties::Info;

	// The news screen's slots and the property worlds they can show properties of, from the CDClient (see HotPropertySlots.h)
	struct NewsWorlds {
		std::vector<HotPropertySlots::Slot> slots;
		std::vector<uint32_t> worlds;
	};

	const NewsWorlds& GetNewsWorlds() {
		static const auto news = [] {
			std::vector<HotPropertySlots::TemplateRow> templates;
			for (const auto& row : CDClientManager::GetTable<CDPropertyTemplateTable>()->GetEntries()) templates.push_back({ row.id, row.mapID, row.spawnName });
			std::vector<HotPropertySlots::EntranceRow> entrances;
			for (const auto& row : CDClientManager::GetTable<CDPropertyEntranceComponentTable>()->GetEntries()) entrances.push_back({ row.mapID, row.propertyName });
			return NewsWorlds{ HotPropertySlots::ResolveSlots(templates, entrances), HotPropertySlots::PropertyWorlds(templates, entrances) };
		}();
		return news;
	}

	HotPropertyInfo ToHotProperty(const IProperty::Info& info, const std::string& ownerName, uint32_t templateId) {
		HotPropertyInfo hot;
		hot.propertyId = info.id;
		hot.ownerId = info.ownerId;
		hot.ownerName = GeneralUtils::UTF8ToUTF16(ownerName);
		hot.reputation = info.reputation;
		hot.templateId = static_cast<int32_t>(templateId);
		hot.name = GeneralUtils::UTF8ToUTF16(info.name); // empty: the client shows the template's name
		hot.description = GeneralUtils::UTF8ToUTF16(info.description);
		hot.performanceCost = info.performanceCost;
		hot.lastPublished = info.lastUpdatedTime;
		hot.cloneId = info.cloneId;
		return hot;
	}
}

// What each slot shows, as chosen on the dashboard (featured_properties, featured_properties_settings), resolved by
// HotPropertySlots::Resolve so no property is shown twice. Every entry carries its slot's template id, whatever
// world the property is on: that is what puts it in the slot. Empty slots are left out.
std::vector<NewsHotProperties::Info> NewsHotProperties::Load() {
	const auto& news = GetNewsWorlds();
	const bool fullAuto = Database::Get()->GetFeaturedPropertiesSettings().fullAuto;
	std::map<uint32_t, IFeaturedProperties::FeaturedSlot> chosen;
	for (const auto& row : Database::Get()->GetFeaturedPropertySlots()) chosen[row.templateId] = row;

	std::vector<HotPropertySlots::Choice> choices;
	for (const auto& slot : news.slots) {
		const auto it = chosen.find(slot.templateId);
		HotPropertySlots::Choice choice{ HotPropertySlots::eMode::AUTO, slot.mapId };
		if (it != chosen.end()) choice = { HotPropertySlots::ModeFromInt(it->second.mode), HotPropertySlots::Location(it->second.zoneId, slot, news.worlds), it->second.propertyId };
		choices.push_back(choice);
	}

	// The candidates, with what to send for each
	std::vector<HotPropertySlots::Candidate> candidates;
	std::map<LWOOBJID, std::pair<IProperty::Info, std::string>> properties;
	for (const auto world : HotPropertySlots::CandidateWorlds(choices, fullAuto)) {
		IProperty::ShowcaseQuery query;
		query.zoneId = world;
		query.sort = IProperty::ShowcaseSort::REPUTATION;
		query.length = HotPropertySlots::CANDIDATES_PER_WORLD;
		for (const auto& entry : Database::Get()->GetShowcaseProperties(query).entries) {
			candidates.push_back({ entry.info.id, entry.info.zoneId, entry.info.reputation });
			properties.emplace(entry.info.id, std::make_pair(entry.info, entry.ownerName));
		}
	}
	for (const auto& choice : choices) {
		if (fullAuto || choice.mode != HotPropertySlots::eMode::PICKED || properties.contains(choice.propertyId)) continue;
		const auto info = Database::Get()->GetPropertyInfo(choice.propertyId);
		const auto owner = info ? Database::Get()->GetCharacterInfo(info->ownerId) : std::nullopt;
		if (!info || !owner || !HotPropertySlots::Featurable(info->modApproved, info->privacyOption, info->zoneId, choice.mapId)) continue;
		candidates.push_back({ info->id, info->zoneId, info->reputation });
		properties.emplace(info->id, std::make_pair(*info, owner->name));
	}

	std::vector<Info> hot;
	const auto showing = HotPropertySlots::Resolve(choices, fullAuto, candidates);
	for (size_t i = 0; i < showing.size(); i++) {
		if (!showing[i].propertyId) continue;
		const auto& [info, ownerName] = properties.at(*showing[i].propertyId);
		hot.push_back(ToHotProperty(info, ownerName, news.slots[i].templateId));
	}
	return hot;
}

NewsHotProperties::Cache::Cache(Loader loader) : m_Loader(std::move(loader)) {}

const std::vector<NewsHotProperties::Info>& NewsHotProperties::Cache::Get(const std::chrono::steady_clock::time_point now) {
	if (!m_Loaded || now - m_LoadedAt > MAX_AGE) {
		try {
			m_Properties = m_Loader();
		} catch (const std::exception& ex) {
			LOG("Failed to load the news screen's top properties: %s", ex.what());
			m_Properties.clear();
		}
		m_LoadedAt = now;
		m_Loaded = true;
	}
	return m_Properties;
}

NewsHotProperties::Cache& NewsHotProperties::Shared() {
	static Cache cache(&Load);
	return cache;
}
