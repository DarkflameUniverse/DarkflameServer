#include "RacingStatsComponent.h"

#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDVehicleTables.h"
#include "Entity.h"
#include "GeneralUtils.h"
#include "ModuleAssemblyComponent.h"

void RacingStatsComponent::LoadDataFromTemplate() {
	const auto* const assembly = m_Parent->GetComponent<ModuleAssemblyComponent>();
	m_Modifiers = assembly ? SumParts(assembly->GetAssemblyPartsLOTs()) : GameMessages::RacingStatModifiers{};
}

void RacingStatsComponent::Startup() {
	LoadDataFromTemplate();
	RegisterMsg(&RacingStatsComponent::MsgGetRacingStatModifiers);
	RegisterMsg(&RacingStatsComponent::MsgSetRacingStatModifiers);
}

bool RacingStatsComponent::MsgGetRacingStatModifiers(GameMessages::GetRacingStatModifiers& msg) {
	msg.modifiers = m_Modifiers;
	return true;
}

bool RacingStatsComponent::MsgSetRacingStatModifiers(GameMessages::SetRacingStatModifiers& msg) {
	m_Modifiers = msg.modifiers;
	return true;
}

GameMessages::RacingStatModifiers RacingStatsComponent::SumParts(const std::u16string& parts) {
	GameMessages::RacingStatModifiers total{};
	auto* const registry = CDClientManager::GetTable<CDComponentsRegistryTable>();
	const auto* const modules = CDClientManager::GetTable<CDRacingModuleComponentTable>();

	std::string part;
	const auto addPart = [&] {
		const auto lot = GeneralUtils::TryParse<LOT>(part);
		part.clear();
		if (!lot) return;
		const auto moduleID = registry->GetByIDAndType(*lot, eReplicaComponentType::RACING_MODULE, -1);
		if (moduleID < 0) return;
		const auto* const row = modules->GetByID(static_cast<uint32_t>(moduleID));
		if (!row) return;
		total.topSpeed += row->topSpeed;
		total.acceleration += row->acceleration;
		total.handling += row->handling;
		total.stability += row->stability;
		total.imagination += row->imagination;
	};

	for (const auto character : parts) {
		if (character == u';' || character == u'+') addPart();
		else part.push_back(static_cast<char>(character));
	}
	addPart();
	return total;
}

float RacingStatsComponent::GetByStatName(const GameMessages::RacingStatModifiers& modifiers, const std::string& name) {
	if (name == "TopSpeed") return modifiers.topSpeed;
	if (name == "Acceleration") return modifiers.acceleration;
	if (name == "Handling") return modifiers.handling;
	if (name == "Stability") return modifiers.stability;
	if (name == "Imagination") return modifiers.imagination;
	return 0.0f;
}
