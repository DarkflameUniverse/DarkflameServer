// Darkflame Universe
// Copyright 2025

#ifndef LXFML_H
#define LXFML_H

#include <string>
#include <string_view>
#include <vector>

#include "NiPoint3.h"

namespace Lxfml {
	// Center Y produced by NormalizePosition when a model has no valid brick positions.
	constexpr float INVALID_Y = 10'000.0f;

	// A stock client cannot place a model above this height.
	constexpr float MAX_VALID_Y = 5'000.0f;

	struct Result {
		std::string lxfml;
		NiPoint3 center;
	};

	// Normalizes a LXFML model to be positioned relative to its local 0, 0, 0 rather than a game worlds 0, 0, 0.
	// Returns a struct of its new center and the updated LXFML containing these edits.
	[[nodiscard]] Result NormalizePosition(const std::string_view data, const NiPoint3& curPosition = NiPoint3Constant::ZERO);
	[[nodiscard]] std::vector<Result> Split(const std::string_view data, const NiPoint3& curPosition = NiPoint3Constant::ZERO);

	// these are only for the migrations due to a bug in one of the implementations.
	[[nodiscard]] Result NormalizePositionOnlyFirstPart(const std::string_view data);
	[[nodiscard]] Result NormalizePositionAfterFirstPart(const std::string_view data, const NiPoint3& position);
};

#endif //!LXFML_H
