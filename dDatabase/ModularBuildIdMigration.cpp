#include "ModularBuildIdMigration.h"

#include <exception>
#include <optional>
#include <string_view>

#include "tinyxml2.h"

#include "Database.h"
#include "eObjectBits.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "UgcModularKey.h"

namespace {
	// How an item's assemblyPartLOTs are saved: the LDF type of a u16string, then the modules
	constexpr std::string_view SAVED_MODULES_PREFIX = "0:";

	// Hands out persistent ids like ObjectIDManager::GetPersistentID, which the migrations can't use:
	// from a range reserved in object_id_tracker, with the CHARACTER bit
	class PersistentIds {
	public:
		LWOOBJID Next() {
			if (!m_Range || m_Range->minID > m_Range->maxID) m_Range = Database::Get()->GetPersistentIdRange();
			LWOOBJID id = m_Range->minID++;
			GeneralUtils::SetBit(id, eObjectBits::CHARACTER);
			return id;
		}

	private:
		std::optional<IObjectIdTracker::Range> m_Range;
	};
}

std::vector<ModularBuildIdMigration::NewBuild> ModularBuildIdMigration::AssignIds(tinyxml2::XMLDocument& document, const std::function<LWOOBJID()>& nextId) {
	std::vector<NewBuild> builds;
	auto* const obj = document.FirstChildElement("obj");
	auto* const inv = obj ? obj->FirstChildElement("inv") : nullptr;
	auto* const items = inv ? inv->FirstChildElement("items") : nullptr;
	if (!items) return builds;

	for (auto* bag = items->FirstChildElement("in"); bag; bag = bag->NextSiblingElement("in")) {
		for (auto* item = bag->FirstChildElement("i"); item; item = item->NextSiblingElement("i")) {
			if (item->Int64Attribute("sk", LWOOBJID_EMPTY) != LWOOBJID_EMPTY) continue;

			const auto* const config = item->FirstChildElement("x");
			const char* const saved = config ? config->Attribute("ma") : nullptr;
			if (!saved) continue;

			std::string_view modules = saved;
			if (!modules.starts_with(SAVED_MODULES_PREFIX)) continue;
			modules.remove_prefix(SAVED_MODULES_PREFIX.size());
			if (modules.empty()) continue;

			const auto id = nextId();
			item->SetAttribute("sk", id);
			builds.push_back({ .id = id, .modules = std::string(modules) });
		}
	}

	return builds;
}

void ModularBuildIdMigration::Run() {
	PersistentIds ids;
	uint32_t buildCount = 0;
	uint32_t characterCount = 0;
	for (const auto characterId : Database::Get()->GetCharacterIdsWithXmlContaining(" ma=\"")) {
		const auto xml = Database::Get()->GetCharacterXml(characterId);
		tinyxml2::XMLDocument document;
		if (xml.empty() || document.Parse(xml.c_str(), xml.size()) != tinyxml2::XML_SUCCESS) {
			LOG("Failed to read the xml of character %llu, its cars and rockets get no build id", characterId);
			continue;
		}

		const auto builds = AssignIds(document, [&ids]() { return ids.Next(); });
		if (builds.empty()) continue;

		// No transaction: the rows inserted are deleted again if the character can't be saved with their ids.
		// Its builds then get their ids when it next loads in a world (InventoryComponent's AssignModularBuildId).
		std::vector<LWOOBJID> inserted;
		try {
			for (const auto& build : builds) {
				Database::Get()->InsertUgcBuild(build.modules, build.id, characterId, UgcModularKey::CombinationId(build.modules));
				inserted.push_back(build.id);
			}

			tinyxml2::XMLPrinter printer(nullptr, true, 0);
			document.Print(&printer);
			Database::Get()->UpdateCharacterXml(characterId, printer.CStr());
		} catch (const std::exception& exception) {
			LOG("Failed to give the cars and rockets of character %llu a build id: %s", characterId, exception.what());
			for (const auto id : inserted) Database::Get()->DeleteUgcBuild(id);
			continue;
		}
		buildCount += static_cast<uint32_t>(builds.size());
		characterCount++;
	}

	LOG("Gave %u cars and rockets of %u characters a build id", buildCount, characterCount);
}
