#include "ItemSetPassiveAbility.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>

#include "DestroyableComponent.h"
#include "SkillComponent.h"
#include "ItemSet.h"
#include "EntityManager.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDScriptComponentTable.h"
#include "CDSkillBehaviorTable.h"
#include "Behavior.h"
#include "eReplicaComponentType.h"
#include "AssetManager.h"
#include "Game.h"
#include "Logger.h"

namespace {
	constexpr std::string_view TriggerScriptFolder = "scripts/equipmenttriggers/";

	std::string Lower(std::string_view text) {
		std::string lower{ text };
		std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
		return lower;
	}

	std::string ScriptFileName(std::string_view scriptName) {
		const auto slash = scriptName.find_last_of("/\\");
		if (slash != std::string_view::npos) scriptName.remove_prefix(slash + 1);
		return Lower(scriptName);
	}

	std::string_view Trim(std::string_view text) {
		while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
		while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
		return text;
	}

	// The text without its Lua line comments (--); none of the scripts have a -- inside a string
	std::string StripComments(std::string_view text) {
		std::string out;
		bool inString = false;
		for (size_t i = 0; i < text.size(); ++i) {
			const char c = text[i];
			if (c == '"') inString = !inString;
			if (!inString && c == '-' && i + 1 < text.size() && text[i + 1] == '-') {
				while (i < text.size() && text[i] != '\n') ++i;
				if (i < text.size()) out += '\n';
				continue;
			}
			out += c;
		}
		return out;
	}

	// Splits on commas outside of quotes and braces
	std::vector<std::string_view> SplitTopLevel(std::string_view text) {
		std::vector<std::string_view> parts;
		int32_t depth = 0;
		bool inString = false;
		size_t start = 0;
		for (size_t i = 0; i < text.size(); ++i) {
			const char c = text[i];
			if (c == '"') inString = !inString;
			else if (inString) continue;
			else if (c == '{' || c == '(') ++depth;
			else if (c == '}' || c == ')') --depth;
			else if (c == ',' && depth == 0) {
				parts.push_back(Trim(text.substr(start, i - start)));
				start = i + 1;
			}
		}
		parts.push_back(Trim(text.substr(start)));
		return parts;
	}

	// The var -> value text of every self:SetVar("name", value) call
	std::map<std::string, std::string> ReadSetVars(std::string_view text) {
		std::map<std::string, std::string> vars;
		constexpr std::string_view call = "SetVar(";
		size_t pos = 0;
		while ((pos = text.find(call, pos)) != std::string_view::npos) {
			pos += call.size();

			// Up to the closing parenthesis outside quotes and braces
			int32_t depth = 1;
			bool inString = false;
			size_t end = pos;
			for (; end < text.size(); ++end) {
				const char c = text[end];
				if (c == '"') inString = !inString;
				else if (inString) continue;
				else if (c == '(' || c == '{') ++depth;
				else if (c == ')' || c == '}') {
					if (--depth == 0) break;
				}
			}
			if (end >= text.size()) break;

			const auto args = SplitTopLevel(text.substr(pos, end - pos));
			pos = end;
			if (args.size() != 2 || args[0].size() < 2 || args[0].front() != '"' || args[0].back() != '"') continue;
			vars[std::string{ args[0].substr(1, args[0].size() - 2) }] = std::string{ args[1] };
		}
		return vars;
	}

	// {Name="Low Armor", Stat="ARMOR", ...} as key -> value, strings without their quotes
	std::map<std::string, std::string> ReadTable(std::string_view value) {
		std::map<std::string, std::string> fields;
		if (value.size() < 2 || value.front() != '{' || value.back() != '}') return fields;
		for (const auto field : SplitTopLevel(value.substr(1, value.size() - 2))) {
			const auto equals = field.find('=');
			if (equals == std::string_view::npos) continue;
			auto fieldValue = Trim(field.substr(equals + 1));
			if (fieldValue.size() >= 2 && fieldValue.front() == '"' && fieldValue.back() == '"') fieldValue = fieldValue.substr(1, fieldValue.size() - 2);
			fields[std::string{ Trim(field.substr(0, equals)) }] = std::string{ fieldValue };
		}
		return fields;
	}

	std::optional<double> ToNumber(const std::string& text) {
		char* end = nullptr;
		const auto number = std::strtod(text.c_str(), &end);
		if (text.empty() || end != text.c_str() + text.size() || !std::isfinite(number)) return std::nullopt;
		return number;
	}

	std::optional<uint32_t> ToCount(const std::map<std::string, std::string>& vars, const char* name) {
		const auto it = vars.find(name);
		if (it == vars.end()) return std::nullopt;
		const auto number = ToNumber(it->second);
		if (!number || *number < 0 || *number > 4294967295.0 || *number != std::floor(*number)) return std::nullopt;
		return static_cast<uint32_t>(*number);
	}

	std::optional<SetTriggerStat> ToStat(const std::string& name) {
		if (name == "HEALTH") return SetTriggerStat::Health;
		if (name == "ARMOR") return SetTriggerStat::Armor;
		if (name == "IMAGINATION") return SetTriggerStat::Imagination;
		return std::nullopt;
	}

	std::optional<SetTriggerOperator> ToOperator(const std::string& name) {
		if (name == "LESS") return SetTriggerOperator::Less;
		if (name == "LESS_EQUAL") return SetTriggerOperator::LessEqual;
		if (name == "GREATER") return SetTriggerOperator::Greater;
		if (name == "GREATER_EQUAL") return SetTriggerOperator::GreaterEqual;
		if (name == "EQUAL") return SetTriggerOperator::Equal;
		if (name == "NOT_EQUAL") return SetTriggerOperator::NotEqual;
		return std::nullopt;
	}

	// The scripts read so far by file name; a script that is no set trigger is kept as nullopt
	std::map<std::string, std::optional<ItemSetStatTrigger>> g_StatTriggerScripts;
	bool g_WarnedNoScripts = false;

	std::optional<ItemSetStatTrigger> ReadStatTriggerScript(const std::string& fileName) {
		if (Game::assetManager == nullptr) return std::nullopt;

		auto stream = Game::assetManager->GetFile(std::string{ TriggerScriptFolder } + fileName);
		if (!stream) {
			if (!g_WarnedNoScripts) {
				g_WarnedNoScripts = true;
				LOG("Could not read %s%s from the client, so item sets with stat triggers (Assembly, Sentinel) will not fire their skills", std::string{ TriggerScriptFolder }.c_str(), fileName.c_str());
			}
			return std::nullopt;
		}

		return ItemSetPassiveAbility::ParseStatTriggerScript(stream.Bytes());
	}
}

bool ItemSetStatTrigger::IsMet(SetTriggerStat changedStat, int32_t statValue) const {
	if (changedStat != stat) return false;

	const auto current = static_cast<float>(statValue);
	switch (op) {
	case SetTriggerOperator::Less: return current < value;
	case SetTriggerOperator::LessEqual: return current <= value;
	case SetTriggerOperator::Greater: return current > value;
	case SetTriggerOperator::GreaterEqual: return current >= value;
	case SetTriggerOperator::Equal: return current == value;
	case SetTriggerOperator::NotEqual: return current != value;
	}
	return false;
}

ItemSetPassiveAbility::ItemSetPassiveAbility(PassiveAbilityTrigger trigger, Entity* parent, ItemSet* itemSet) {
	m_Trigger = trigger;
	m_Parent = parent;
	m_ItemSet = itemSet;

	m_Cooldown = 0.0f;
}

void ItemSetPassiveAbility::Trigger(PassiveAbilityTrigger trigger, Entity* target) {
	// Stat abilities fire through TriggerStat, which knows the stat
	if (trigger == PassiveAbilityTrigger::StatChanged || m_Trigger != trigger || m_Cooldown > 0.0f) {
		return;
	}

	Activate(target);
}

void ItemSetPassiveAbility::TriggerStat(SetTriggerStat stat, int32_t value) {
	if (m_Trigger != PassiveAbilityTrigger::StatChanged || m_Cooldown > 0.0f || !m_StatTrigger.IsMet(stat, value)) {
		return;
	}

	Activate();
}

void ItemSetPassiveAbility::Update(float deltaTime) {
	if (m_Cooldown > 0.0f) {
		m_Cooldown -= deltaTime;
	}
}

void ItemSetPassiveAbility::Activate(Entity* target) {
	if (m_Trigger == PassiveAbilityTrigger::EnemySmashed) {
		OnEnemySmashed(target);

		return;
	}

	auto* destroyableComponent = m_Parent->GetComponent<DestroyableComponent>();
	auto* skillComponent = m_Parent->GetComponent<SkillComponent>();

	if (destroyableComponent == nullptr || skillComponent == nullptr) {
		return;
	}

	Game::entityManager->SerializeEntity(m_Parent);

	if (m_ItemSet->GetEquippedCount() < m_StatTrigger.itemsRequired) return;

	m_Cooldown = m_StatTrigger.cooldown;
	skillComponent->CastSkill(m_StatTrigger.skillID, m_Parent->GetObjectID());
}

const ItemSetStatTrigger* ItemSetPassiveAbility::GetStatTriggerForScript(std::string_view scriptName) {
	const auto fileName = ScriptFileName(scriptName);
	if (fileName.empty()) return nullptr;

	auto it = g_StatTriggerScripts.find(fileName);
	if (it == g_StatTriggerScripts.end()) it = g_StatTriggerScripts.emplace(fileName, ReadStatTriggerScript(fileName)).first;

	return it->second ? &*it->second : nullptr;
}

void ItemSetPassiveAbility::ClearStatTriggerCache() {
	g_StatTriggerScripts.clear();
	g_WarnedNoScripts = false;
}

std::optional<ItemSetStatTrigger> ItemSetPassiveAbility::ParseStatTriggerScript(std::string_view text) {
	const auto code = StripComments(text);
	if (Lower(code).find("skillsettriggertemplate") == std::string::npos) return std::nullopt;

	const auto vars = ReadSetVars(code);
	const auto triggerVar = vars.find("trigger");
	if (triggerVar == vars.end()) return std::nullopt;

	const auto trigger = ReadTable(triggerVar->second);
	const auto statName = trigger.find("Stat");
	const auto operatorName = trigger.find("Operator");
	const auto valueText = trigger.find("Value");
	if (statName == trigger.end() || operatorName == trigger.end() || valueText == trigger.end()) return std::nullopt;

	const auto stat = ToStat(statName->second);
	const auto op = ToOperator(operatorName->second);
	const auto value = ToNumber(valueText->second);
	const auto skillID = ToCount(vars, "skillID");
	const auto itemsRequired = ToCount(vars, "itemsRequired");
	const auto setID = ToCount(vars, "skillSet");
	if (!stat || !op || !value || !skillID || !itemsRequired || !setID) return std::nullopt;

	// The template only waits between casts for a faction skill
	float cooldown = 0.0f;
	const auto isFaction = vars.find("isFactionSkill");
	if (isFaction != vars.end() && isFaction->second == "true") {
		const auto time = vars.find("factionCooldownTime");
		const auto seconds = time == vars.end() ? std::nullopt : ToNumber(time->second);
		if (seconds && *seconds > 0) cooldown = static_cast<float>(*seconds);
	}

	return ItemSetStatTrigger{ *stat, *op, static_cast<float>(*value), *skillID, *itemsRequired, *setID, cooldown };
}

std::vector<ItemSetStatTrigger> ItemSetPassiveAbility::FindStatTriggers(uint32_t itemSetID, const std::vector<LOT>& items) {
	std::vector<ItemSetStatTrigger> triggers;

	auto* registryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
	auto* scriptTable = CDClientManager::GetTable<CDScriptComponentTable>();

	for (const auto lot : items) {
		const auto scriptComponentID = registryTable->GetByIDAndType(lot, eReplicaComponentType::SCRIPT, -1);
		if (scriptComponentID < 0) continue;

		const auto* trigger = GetStatTriggerForScript(scriptTable->GetByID(scriptComponentID).script_name);

		// Like the script, only fire for the set it was written for
		if (!trigger || trigger->setID != itemSetID) continue;

		// Every item of a set carries the same script, but only one of them casts the skill
		const auto alreadyFound = std::any_of(triggers.begin(), triggers.end(), [trigger](const ItemSetStatTrigger& found) {
			return found.stat == trigger->stat && found.op == trigger->op && found.skillID == trigger->skillID;
		});
		if (!alreadyFound) triggers.push_back(*trigger);
	}

	return triggers;
}

std::vector<ItemSetOnKillSkill> ItemSetPassiveAbility::FindOnKillSkills(const std::array<std::vector<uint32_t>, 5>& skillSets) {
	std::vector<ItemSetOnKillSkill> onKillSkills;

	auto* skillTable = CDClientManager::GetTable<CDSkillBehaviorTable>();

	for (size_t tier = 0; tier < skillSets.size(); ++tier) {
		for (const auto skillID : skillSets[tier]) {
			const auto behaviorID = skillTable->GetSkillByID(skillID).behaviorID;
			if (behaviorID == 0) continue;

			if (Behavior::GetBehaviorTemplate(behaviorID) != BehaviorTemplate::DARK_INSPIRATION) continue;

			// The client keys the status effect by behavior ID, so a behavior repeated in a higher tier
			// (e.g. the Sentinel rank 3 armor repair at 5 and 6 items) does not stack. Keep the lowest tier.
			const auto alreadyFound = std::any_of(onKillSkills.begin(), onKillSkills.end(), [behaviorID](const ItemSetOnKillSkill& found) {
				return found.behaviorID == behaviorID;
			});
			if (alreadyFound) continue;

			onKillSkills.push_back({ static_cast<uint32_t>(tier + 2), skillID, behaviorID });
		}
	}

	return onKillSkills;
}

std::vector<ItemSetPassiveAbility> ItemSetPassiveAbility::FindAbilities(uint32_t itemSetID, const std::vector<LOT>& items, const std::array<std::vector<uint32_t>, 5>& skillSets, Entity* parent, ItemSet* itemSet) {
	std::vector<ItemSetPassiveAbility> abilities;

	for (const auto& statTrigger : FindStatTriggers(itemSetID, items)) {
		auto& ability = abilities.emplace_back(PassiveAbilityTrigger::StatChanged, parent, itemSet);
		ability.m_StatTrigger = statTrigger;
	}

	auto onKillSkills = FindOnKillSkills(skillSets);
	if (!onKillSkills.empty()) {
		auto& ability = abilities.emplace_back(PassiveAbilityTrigger::EnemySmashed, parent, itemSet);
		ability.m_OnKillSkills = std::move(onKillSkills);
	}

	return abilities;
}

void ItemSetPassiveAbility::OnEnemySmashed(Entity* target) {
	if (!target) return;

	auto* destroyableComponent = m_Parent->GetComponent<DestroyableComponent>();
	auto* skillComponent = m_Parent->GetComponent<SkillComponent>();

	if (destroyableComponent == nullptr || skillComponent == nullptr) {
		return;
	}

	const auto equippedCount = m_ItemSet->GetEquippedCount();

	// The client adds a status effect for each DarkInspiration set skill when it is cast on equip,
	// which casts the behavior's action when the wearer kills something of a faction in its faction_list.
	// A tier's skills stay cast while at least that many items are equipped.
	for (const auto& onKillSkill : m_OnKillSkills) {
		if (equippedCount < onKillSkill.itemsRequired) continue;

		SkillComponent::CalculateUnmanaged(onKillSkill.behaviorID, m_Parent->GetObjectID(), target->GetObjectID());
	}

	Game::entityManager->SerializeEntity(m_Parent);
}
