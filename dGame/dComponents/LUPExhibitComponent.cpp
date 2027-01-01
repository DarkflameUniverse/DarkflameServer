#include "LUPExhibitComponent.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "Amf3.h"

LUPExhibitComponent::LUPExhibitComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&LUPExhibitComponent::MsgGetObjectReportInfo);
}

void LUPExhibitComponent::Update(float deltaTime) {
	m_UpdateTimer += deltaTime;
	if (m_UpdateTimer > 20.0f) {
		NextLUPExhibit();
		m_UpdateTimer = 0.0f;
	}
}

void LUPExhibitComponent::NextLUPExhibit() {
	m_LUPExhibitIndex++;
	m_DirtyLUPExhibit = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void LUPExhibitComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(m_DirtyLUPExhibit);
	if (m_DirtyLUPExhibit) {
		outBitStream.Write(m_LUPExhibits[m_LUPExhibitIndex % m_LUPExhibits.size()]);
		if (!bIsInitialUpdate) m_DirtyLUPExhibit = false;
	}
}

bool LUPExhibitComponent::MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& showcaseInfo = reportInfo.info->PushDebug("Showcase");
	showcaseInfo.PushDebug<AMFIntValue>("Component Type") = GeneralUtils::ToUnderlying(ComponentType);
	showcaseInfo.PushDebug<AMFIntValue>("Component ID") = GetComponentID();
	showcaseInfo.PushDebug<AMFIntValue>("Current Exhibit LOT", "LOT") = m_LUPExhibits[m_LUPExhibitIndex % m_LUPExhibits.size()];
	showcaseInfo.PushDebug<AMFDoubleValue>("Seconds since last exhibit change") = m_UpdateTimer;

	return true;
}
