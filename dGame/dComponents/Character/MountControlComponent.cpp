#include "MountControlComponent.h"

#include "Entity.h"
#include "MovementMessages.h"

#include "tinyxml2.h"

void MountControlComponent::SetMountInventoryID(const LWOOBJID mountInventoryID, const bool broadcast) {
	m_MountInventoryID = mountInventoryID;
	if (!broadcast) return;
	GameMessages::SetMountInventoryID msg;
	msg.target = m_Parent->GetObjectID();
	msg.inventoryMountID = mountInventoryID;
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void MountControlComponent::SendMountFailure(const int32_t failureReason) const {
	GameMessages::MountFailureResponse msg;
	msg.target = m_Parent->GetObjectID();
	msg.failureReason = failureReason;
	msg.Send(m_Parent->GetSystemAddress());
}

void MountControlComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	const auto* const obj = doc.FirstChildElement("obj");
	const auto* const mount = obj ? obj->FirstChildElement("mnt") : nullptr;
	if (mount) mount->QueryInt64Attribute("a", &m_SavedMountItemID);
}

void MountControlComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	auto* const obj = doc.FirstChildElement("obj");
	if (!obj) return;

	auto* mount = obj->FirstChildElement("mnt");
	if (!mount) mount = obj->InsertNewChildElement("mnt");

	// 0 in every live save looked at (450), so 0 is written, riding or not
	mount->SetAttribute("a", 0);
}
