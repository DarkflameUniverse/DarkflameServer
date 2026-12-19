#include "ActionContext.h"

#include <limits>
#include <stdexcept>

#include "Amf3.h"

ActionContext::ActionContext(const AMFArrayValue& arguments, const std::string_view customStateKey, const std::string_view customStripKey)
	: m_StripId{ GetStripIdFromArgument(arguments, customStripKey) }
	, m_StateId{ GetBehaviorStateFromArgument(arguments, customStateKey) } {
}

BehaviorState ActionContext::GetBehaviorStateFromArgument(const AMFArrayValue& arguments, const std::string_view key) const {
	const auto* const stateIDValue = arguments.Get<double>(key);
	if (!stateIDValue) throw std::invalid_argument("Unable to find behavior state from argument \"" + std::string{ key } + "\"");

	// Written so that NaN fails the check too
	const auto stateID = stateIDValue->GetValue();
	if (!(stateID >= 0.0 && stateID <= static_cast<double>(BehaviorState::STAR_STATE))) {
		throw std::invalid_argument("Behavior state " + std::to_string(stateID) + " from argument \"" + std::string{ key } + "\" is out of range");
	}

	return static_cast<BehaviorState>(stateID);
}

StripId ActionContext::GetStripIdFromArgument(const AMFArrayValue& arguments, const std::string_view key) const {
	const auto* const stripIdValue = arguments.Get<double>(key);
	if (!stripIdValue) throw std::invalid_argument("Unable to find strip ID from argument \"" + std::string{ key } + "\"");

	// Written so that NaN fails the check too
	const auto stripID = stripIdValue->GetValue();
	if (!(stripID >= 0.0 && stripID <= static_cast<double>(std::numeric_limits<StripId>::max()))) {
		throw std::invalid_argument("Strip ID " + std::to_string(stripID) + " from argument \"" + std::string{ key } + "\" is out of range");
	}

	return static_cast<StripId>(stripID);
}
