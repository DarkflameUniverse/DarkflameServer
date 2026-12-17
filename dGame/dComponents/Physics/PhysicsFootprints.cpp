#include "PhysicsFootprints.h"

#include "dpWorld.h"

#include <algorithm>
#include <cmath>

using PhysicsFootprints::Shape;

std::string PhysicsFootprints::AssetKey(const std::string_view physicsAsset) {
	return dNavFootprints::NormalizeAssetName(physicsAsset);
}

std::span<const Shape> PhysicsFootprints::Get(const std::string_view physicsAsset) {
	const auto* const footprints = dpWorld::GetFootprints();
	if (!footprints) return {};
	const auto* const shapes = footprints->GetAssetShapes(physicsAsset);
	if (!shapes) return {};
	return *shapes;
}

std::vector<dNavFootprint> PhysicsFootprints::Place(const std::span<const Shape> shapes, const NiPoint3& position, const NiQuaternion& rotation, const float scale) {
	std::vector<dNavFootprint> placed;
	placed.reserve(shapes.size());
	const auto right = QuatUtils::Right(rotation);
	const auto up = QuatUtils::Up(rotation);
	const auto forward = QuatUtils::Forward(rotation);
	// The rotation's turn about the vertical axis: where it takes the x axis, seen from above
	const float turn = std::atan2(-right.z, right.x);
	for (const auto& shape : shapes) {
		dNavFootprint footprint;
		footprint.center = position + (right * shape.center.x + up * shape.center.y + forward * shape.center.z) * scale;
		if (shape.kind == Shape::eKind::CYLINDER) {
			footprint.shape = dNavFootprint::eShape::CYLINDER;
			footprint.radius = shape.radius * scale;
			footprint.height = shape.height * scale;
		} else {
			footprint.halfExtents = shape.halfExtents * scale;
			footprint.yaw = shape.yaw + turn;
		}
		placed.push_back(footprint);
	}
	return placed;
}
