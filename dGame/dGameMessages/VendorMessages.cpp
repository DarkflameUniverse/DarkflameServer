#include "VendorMessages.h"

#include "AchievementVendorComponent.h"
#include "BitStreamUtils.h"
#include "CharacterComponent.h"
#include "DonationVendorComponent.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"
#include "eVendorTransactionResult.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "PropertyVendorComponent.h"
#include "User.h"
#include "UserManager.h"
#include "VendorComponent.h"

namespace GameMessages {
	void VendorOpenWindow::Serialize(RakNet::BitStream& bitStream) const {}

	bool VendorOpenWindow::Deserialize(RakNet::BitStream& bitStream) {
		return true;
	}

	void RequestVendorStatusUpdate::Serialize(RakNet::BitStream& bitStream) const {}

	bool RequestVendorStatusUpdate::Deserialize(RakNet::BitStream& bitStream) {
		return true;
	}

	void VendorStatusUpdate::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(bUpdateOnly);
		bitStream.Write<uint32_t>(inventoryList.size());
		for (const auto& entry : inventoryList) {
			bitStream.Write(entry.lot);
			bitStream.Write(entry.sortPriority);
		}
	}

	bool VendorStatusUpdate::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(bUpdateOnly));
		uint32_t count{};
		VALIDATE_READ(bitStream.Read(count));
		// Each entry is 8 bytes; refuse counts the stream cannot hold before allocating.
		if (static_cast<uint64_t>(count) * 64 > bitStream.GetNumberOfUnreadBits()) return false;
		inventoryList.resize(count);
		for (auto& entry : inventoryList) {
			VALIDATE_READ(bitStream.Read(entry.lot));
			VALIDATE_READ(bitStream.Read(entry.sortPriority));
		}
		return true;
	}

	void VendorTransactionResult::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(iResult);
	}

	bool VendorTransactionResult::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(iResult));
		return true;
	}

	void BuyFromVendor::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(confirmed);
		BitStreamUtils::WriteOptional(bitStream, count, 1);
		bitStream.Write(item);
	}

	bool BuyFromVendor::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(confirmed));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, count, 1));
		VALIDATE_READ(bitStream.Read(item));
		return true;
	}

	void SellToVendor::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, count, 1);
		bitStream.Write(itemObjID);
	}

	bool SellToVendor::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, count, 1));
		VALIDATE_READ(bitStream.Read(itemObjID));
		return true;
	}

	void BuybackFromVendor::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(confirmed);
		BitStreamUtils::WriteOptional(bitStream, count, 1);
		bitStream.Write(item);
	}

	bool BuybackFromVendor::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(confirmed));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, count, 1));
		VALIDATE_READ(bitStream.Read(item));
		return true;
	}

	void AddDonationItem::Serialize(RakNet::BitStream& bitStream) const {
		BitStreamUtils::WriteOptional(bitStream, count, 1u);
		bitStream.Write(itemObjID);
	}

	bool AddDonationItem::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, count, 1u));
		VALIDATE_READ(bitStream.Read(itemObjID));
		return true;
	}

	void RemoveDonationItem::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(confirmed);
		BitStreamUtils::WriteOptional(bitStream, count, 1u);
		bitStream.Write(itemObjID);
	}

	bool RemoveDonationItem::Deserialize(RakNet::BitStream& bitStream) {
		VALIDATE_READ(bitStream.Read(confirmed));
		VALIDATE_READ(BitStreamUtils::ReadOptional(bitStream, count, 1u));
		VALIDATE_READ(bitStream.Read(itemObjID));
		return true;
	}

	void ConfirmDonationOnPlayer::Serialize(RakNet::BitStream& bitStream) const {
		bitStream.Write(vendorID);
	}

	bool ConfirmDonationOnPlayer::Deserialize(RakNet::BitStream& bitStream) {
		// The old handler read nothing; keep accepting the message even if vendorID is missing.
		if (!bitStream.Read(vendorID)) vendorID = LWOOBJID_EMPTY;
		return true;
	}

	void CancelDonationOnPlayer::Serialize(RakNet::BitStream& bitStream) const {}

	bool CancelDonationOnPlayer::Deserialize(RakNet::BitStream& bitStream) {
		return true;
	}

}
