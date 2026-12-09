#include "ModuleAssemblyComponent.h"
#include "EntityManager.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"

ModuleAssemblyComponent::ModuleAssemblyComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	m_SubKey = LWOOBJID_EMPTY;
	m_UseOptionalParts = false;
	m_AssemblyPartsLOTs = u"";
	RegisterMsg(&ModuleAssemblyComponent::MsgModuleAssemblyQueryData);
}

ModuleAssemblyComponent::~ModuleAssemblyComponent() {

}

void ModuleAssemblyComponent::SetSubKey(LWOOBJID value) {
	m_SubKey = value;
}

LWOOBJID ModuleAssemblyComponent::GetSubKey() const {
	return m_SubKey;
}

void ModuleAssemblyComponent::SetUseOptionalParts(bool value) {
	m_UseOptionalParts = value;
}

bool ModuleAssemblyComponent::GetUseOptionalParts() const {
	return m_UseOptionalParts;
}

void ModuleAssemblyComponent::SetAssemblyPartsLOTs(const std::u16string& value) {
	std::u16string val{};

	val.reserve(value.size() + 1);

	for (auto character : value) {
		if (character == '+') character = ';';

		val.push_back(character);
	}

	val.push_back(';');

	m_AssemblyPartsLOTs = val;
}

const std::u16string& ModuleAssemblyComponent::GetAssemblyPartsLOTs() const {
	return m_AssemblyPartsLOTs;
}

void ModuleAssemblyComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (bIsInitialUpdate) {
		outBitStream.Write1();

		outBitStream.Write(m_SubKey != LWOOBJID_EMPTY);
		if (m_SubKey != LWOOBJID_EMPTY) {
			outBitStream.Write(m_SubKey);
		}

		outBitStream.Write(m_UseOptionalParts);

		outBitStream.Write<uint16_t>(m_AssemblyPartsLOTs.size());
		for (char16_t character : m_AssemblyPartsLOTs) {
			outBitStream.Write(character);
		}
	}
}

void ModuleAssemblyComponent::Run(float deltaTime) {

}


bool ModuleAssemblyComponent::MsgModuleAssemblyQueryData(GameMessages::NetGameMsgEvent<GameMessages::ModuleAssemblyQueryData>& event) {
	if (event.IsFromClient() && !event.SenderControlsTarget(m_Parent)) {
		const auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
		const auto* const race = zoneControl ? zoneControl->GetComponent<RacingControlComponent>() : nullptr;
		if (!race || !race->IsRacingVehicle(m_Parent->GetObjectID())) {
			LOG("Object %llu (LOT %i) is neither driven by the player that asked for its assembly nor a car of the race", m_Parent->GetObjectID(), m_Parent->GetLOT());
			return false;
		}
	}

	LOG("Got Query from %i", m_Parent->GetLOT());
	LOG("Returning assembly %s", GeneralUtils::UTF16ToWTF8(GetAssemblyPartsLOTs()).c_str());

	GameMessages::ModuleAssemblyDBDataForClient response;
	response.target = m_Parent->GetObjectID();
	response.assemblyID = GetSubKey();
	response.blob = GetAssemblyPartsLOTs();
	response.Send(UNASSIGNED_SYSTEM_ADDRESS);
	return true;
}
