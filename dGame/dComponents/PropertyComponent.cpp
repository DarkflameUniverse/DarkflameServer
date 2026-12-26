#include "PropertyComponent.h"

#include "Amf3.h"
#include "GameMessages.h"
#include "GeneralUtils.h"

PropertyComponent::PropertyComponent(Entity* const parentEntity, const int32_t componentID) : Component{ parentEntity, componentID } {
	RegisterMsg(&PropertyComponent::MsgGetObjectReportInfo);
}

bool PropertyComponent::MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& propertyInfo = reportInfo.info->PushDebug("Property");
	propertyInfo.PushDebug<AMFIntValue>("Component Type") = GeneralUtils::ToUnderlying(ComponentType);

	return true;
}
