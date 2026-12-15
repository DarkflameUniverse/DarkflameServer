#include "BehaviorMessageBase.h"

#include <limits>

#include "Amf3.h"
#include "BehaviorStates.h"
#include "dCommonVars.h"

LWOOBJID BehaviorMessageBase::GetBehaviorIdFromArgument(const AMFArrayValue& arguments) {
	static constexpr std::string_view key = "BehaviorID";
	const auto* const behaviorIDValue = arguments.Get<std::string>(key);
	LWOOBJID behaviorId = DefaultBehaviorId;

	if (behaviorIDValue && behaviorIDValue->GetValueType() == eAmf::String) {
		behaviorId =
			GeneralUtils::TryParse<LWOOBJID>(behaviorIDValue->GetValue()).value_or(behaviorId);
	} else if (arguments.Get(key) && arguments.Get(key)->GetValueType() != eAmf::Undefined) {
		throw std::invalid_argument("Unable to find behavior ID");
	}

	return behaviorId;
}

int32_t BehaviorMessageBase::GetActionIndexFromArgument(const AMFArrayValue& arguments, const std::string_view keyName) const {
	const auto* const actionIndexAmf = arguments.Get<double>(keyName);
	if (!actionIndexAmf) throw std::invalid_argument("Unable to find actionIndex");

	// Written so that NaN fails the check too
	const auto actionIndex = actionIndexAmf->GetValue();
	if (!(actionIndex >= std::numeric_limits<int32_t>::min() && actionIndex <= std::numeric_limits<int32_t>::max())) {
		throw std::invalid_argument("Action index " + std::to_string(actionIndex) + " from argument \"" + std::string{ keyName } + "\" is out of range");
	}

	return static_cast<int32_t>(actionIndex);
}
