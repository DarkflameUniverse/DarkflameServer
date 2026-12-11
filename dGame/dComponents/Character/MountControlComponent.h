#ifndef MOUNTCONTROLCOMPONENT_H
#define MOUNTCONTROLCOMPONENT_H

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

/**
 * Mount control (111): the character's riding of mounts, as the client's LWOMountControlComponent: the client makes it (componentID -1) with every character
 * (LWOCharacterComponent::Factory). It keeps the mount item the character rides (the client's SetMountInventoryID and
 * GetMountInventoryID) and writes the mount element of the character's save as live did: <mnt a="0"/> in all 450 live
 * saves looked at, so always 0.
 */
class MountControlComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::MOUNT_CONTROL;

	MountControlComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}

	// LWOMountControlComponent::LoadFromSaveData: <mnt a>, the mount item of the save
	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;

	// Writes <mnt a="0"/>, as live did, also while a mount is ridden
	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	// The mount item the save named (a save may hold one that is not 0). Nothing is mounted from it.
	LWOOBJID GetSavedMountItemID() const { return m_SavedMountItemID; }

	// The mount item being ridden (empty: none)
	LWOOBJID GetMountInventoryID() const { return m_MountInventoryID; }
	// Sets the mount item being ridden; with broadcast, every client hears it (SetMountInventoryID)
	void SetMountInventoryID(LWOOBJID mountInventoryID, bool broadcast = false);

	// The rider's client is told why the mount could not be used (MountFailureResponse)
	void SendMountFailure(int32_t failureReason) const;

private:
	LWOOBJID m_SavedMountItemID = LWOOBJID_EMPTY;
	LWOOBJID m_MountInventoryID = LWOOBJID_EMPTY;
};

#endif // MOUNTCONTROLCOMPONENT_H
