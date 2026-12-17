#ifndef PHYSICSFOOTPRINTS_H
#define PHYSICSFOOTPRINTS_H

#include "dNavMesh.h"
#include "dNavFootprints.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

/**
 * The upright shapes the collision of a physics asset stands in, measured from the client's collision files: up to
 * three boxes turned about the vertical axis, or a cylinder. They come from the footprints file the zone's navmesh
 * loads with (dpWorld::GetFootprints, footprints.sqlite); without it no asset has shapes.
 */
namespace PhysicsFootprints {
	// A box's center or a cylinder's bottom center, a box's half size and turn (its x axis is (cos yaw, 0, -sin yaw)),
	// a cylinder's radius and height, in the asset's own space
	using Shape = dNavObstacleShape;

	// A physics asset's name as the footprints key it: lower case, '/' between folders, no doubled or leading '/'
	[[nodiscard]] std::string AssetKey(std::string_view physicsAsset);

	// The shapes of a physics asset (any spelling of its name), none when the footprints don't have it
	[[nodiscard]] std::span<const Shape> Get(std::string_view physicsAsset);

	/**
	 * The shapes in the world, for an object at this position, rotation and scale: placed by the whole rotation, turned
	 * by its part about the vertical axis only (a tilted object keeps upright shapes).
	 */
	[[nodiscard]] std::vector<dNavFootprint> Place(std::span<const Shape> shapes, const NiPoint3& position, const NiQuaternion& rotation, float scale);
};

#endif //!PHYSICSFOOTPRINTS_H
