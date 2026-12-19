#include "ChoiceBuildComponent.h"

#include "BitStream.h"

ChoiceBuildComponent::ChoiceBuildComponent(Entity* const parent, const int32_t componentID) : Component{ parent, componentID } {
}

void ChoiceBuildComponent::Serialize(RakNet::BitStream& outBitStream, bool isConstruction) {
	outBitStream.Write(isConstruction || m_Dirty);
	if (isConstruction || m_Dirty) {
		outBitStream.Write(m_State);
		outBitStream.Write(m_ChildObject);
		outBitStream.Write(m_UserID);
		if (!isConstruction) m_Dirty = false;
	}
}

void ChoiceBuildComponent::SetState(const eState state, const LWOOBJID childObject, const LWOOBJID userID) {
	m_State = state;
	m_ChildObject = childObject;
	m_UserID = userID;
	m_Dirty = true;
}
