#ifndef __DONATIONVENDORCOMPONENT__H__
#define __DONATIONVENDORCOMPONENT__H__

#include "BaseVendorComponent.h"
#include "eReplicaComponentType.h"

struct ObjectLoadState;
namespace GameMessages {
	struct AddDonationItem;
	struct RemoveDonationItem;
}

class Entity;

class DonationVendorComponent final : public BaseVendorComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::DONATION_VENDOR;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);
	DonationVendorComponent(Entity* parent, const int32_t componentID);

	void LoadConfigData() override;
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;
	uint32_t GetActivityID() {return m_ActivityId;};
	void SubmitDonation(uint32_t count);

	// AddDonationItem from a player: moves count of the item into their donation inventory.
	void AddDonationItem(Entity& player, LWOOBJID itemObjID, uint32_t count);

	// The donation window's messages from a client. They are for the donation vendor the player is using (the one
	// they used last, as the client's interaction) and the player's own items: an item is given from their inventory
	// and taken back from their donation inventory.
	bool MsgAddDonationItem(GameMessages::NetGameMsgEvent<GameMessages::AddDonationItem>& event);
	bool MsgRemoveDonationItem(GameMessages::NetGameMsgEvent<GameMessages::RemoveDonationItem>& event);

	// ConfirmDonationOnPlayer: the player donates everything in their donation inventory to this vendor.
	void ConfirmDonation(Entity& player);

protected:
	// Using the donation vendor is what the player's donations go to
	void OnUsedBy(Entity& user) override;

private:
	// Whether sender is a client's player who is using this donation vendor
	bool IsUsedBy(const Entity* sender) const;

	bool m_DirtyDonationVendor = false;
	float m_PercentComplete = 0.0;
	int32_t m_TotalDonated = 0;
	int32_t m_TotalRemaining = 0;
	uint32_t m_ActivityId = 0;
	int32_t m_Goal = 0;
};


#endif  //!__DONATIONVENDORCOMPONENT__H__
