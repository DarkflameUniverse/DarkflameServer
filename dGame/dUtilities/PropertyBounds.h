#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "NiPoint3.h"

// Whether a box is inside a property plot, as the client decides it from the boundary path and build height that
// DownloadPropertyData gives it.
namespace PropertyBounds {
	// What the check answers (the client's values)
	enum Result : int32_t {
		NoPath = -1,       // the property has no boundary path
		Inside = 0,
		TooWide = 1,       // the box is wider than the plot (3 when it is too long as well, or instead)
		TooTall = 2,       // the box is taller than the plot's build space
		TooLong = 3,
		CentreOutside = 4, // the box's centre is outside the boundary polygon
		Outside = 5        // a side of the box is outside the plot's box, or a bottom corner outside the polygon
	};

	// The point's side of the boundary edge nearest to it, heights ignored.
	// The path is a closed polygon whose points run so that the inside is on the positive side of every edge; distance,
	// when given, receives the distance to that nearest edge.
	bool PointInPolygonXZ(const NiPoint3& point, const std::vector<NiPoint3>& path, float* distance = nullptr);

	// The plot is the box around the path's points; with checkHeight
	// and a build height it reaches up to the path's lowest point plus maxBuildHeight (there is no floor). The box must
	// fit in it, and its centre and four bottom corners must be inside the polygon.
	int32_t CheckBoxAgainstPath(const NiPoint3& boxMin, const NiPoint3& boxMax, const std::vector<NiPoint3>& path, bool checkHeight, float maxBuildHeight, float* distance = nullptr);

	// A placed model's position against the plot. The server does not hold a model's box, so only the point is tested:
	// this never refuses what the box test would allow for a model that stands on its position.
	inline bool IsPositionInside(const NiPoint3& position, const std::vector<NiPoint3>& path, const float maxBuildHeight) {
		const auto result = CheckBoxAgainstPath(position, position, path, true, maxBuildHeight);
		// Nothing to test against is not a refusal
		return result == Inside || result == NoPath;
	}

	// How far a path point may be from the ground under it and still count as on it (navmesh error)
	constexpr float GROUND_TOLERANCE = 3.0f;

	// The client takes the build ceiling from the path's heights (see CheckBoxAgainstPath), so the path must sit on the
	// ground, as the stock paths do. groundAt gives the ground height under a point, or nothing where there is none.
	// A path whose points all lie within GROUND_TOLERANCE of their ground (or with no ground at all) is kept as it is.
	// Otherwise each point takes its ground height, and a point with no ground takes the lowest ground found under the
	// others, so that no guessed height is left to raise the ceiling.
	std::vector<NiPoint3> SnapPathToGround(const std::vector<NiPoint3>& path, const std::function<std::optional<float>(const NiPoint3&)>& groundAt);
}
