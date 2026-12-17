#ifndef PHYSICSFOOTPRINTS_H
#define PHYSICSFOOTPRINTS_H

#include "dNavMesh.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

/**
 * The upright shapes the collision of a physics asset stands in, measured from the client's collision files: up to
 * three boxes turned about the vertical axis, or a cylinder. Used where the navmesh needs to know what an object
 * covers (doors, gates, quick builds, moving platforms); kept to the assets of objects with simple physics and a
 * quick build or moving platform component.
 */
namespace PhysicsFootprints {
	struct Shape {
		enum class eKind : uint8_t { BOX, CYLINDER };
		eKind kind = eKind::BOX;
		// A box's center, a cylinder's bottom center, in the asset's own space
		NiPoint3 center{};
		// A box's half size along its own axes
		NiPoint3 halfExtents{};
		// A box's turn about the vertical axis, in radians: its x axis is (cos yaw, 0, -sin yaw)
		float yaw = 0.0f;
		float radius = 0.0f;
		float height = 0.0f;
	};

	// A physics asset's name as the table keys it: lower case, '/' between folders, no doubled or leading '/'
	[[nodiscard]] std::string AssetKey(std::string_view physicsAsset);

	// The shapes of a physics asset (any spelling of its name), none when it isn't in the table
	[[nodiscard]] std::span<const Shape> Get(std::string_view physicsAsset);

	/**
	 * The shapes in the world, for an object at this position, rotation and scale: placed by the whole rotation, turned
	 * by its part about the vertical axis only (a tilted object keeps upright shapes).
	 */
	[[nodiscard]] std::vector<dNavFootprint> Place(std::span<const Shape> shapes, const NiPoint3& position, const NiQuaternion& rotation, float scale);
};

#endif //!PHYSICSFOOTPRINTS_H
