#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "NiPoint3.h"
#include "NiQuaternion.h"

/**
 * One shape an object cuts out of the navmesh, in the zone's space, in the terms the tile cache takes:
 * - a box: center, half extents and a turn about +Y (yaw, radians; the box's own x axis points along
 *   (cos yaw, 0, -sin yaw));
 * - an upright cylinder: bottom center, radius and height.
 */
struct dNavObstacleShape {
	enum class eKind : uint8_t { BOX, CYLINDER };
	eKind kind = eKind::BOX;
	NiPoint3 center; // the box's center, the cylinder's bottom center
	NiPoint3 halfExtents;
	float yaw = 0.0f;
	float radius = 0.0f;
	float height = 0.0f;

	static dNavObstacleShape Box(const NiPoint3& center, const NiPoint3& halfExtents, float yaw) {
		return { eKind::BOX, center, halfExtents, yaw, 0.0f, 0.0f };
	}
	static dNavObstacleShape Cylinder(const NiPoint3& bottomCenter, float radius, float height) {
		return { eKind::CYLINDER, bottomCenter, NiPoint3Constant::ZERO, 0.0f, radius, height };
	}
};

/**
 * The obstacle footprints of the physics assets (footprints.sqlite, made by the navmesh tool from the client's
 * collision files): each asset's collision fitted with up to three boxes turned about the vertical axis or one
 * upright cylinder, in the asset's own space, and the asset each LOT's physics uses. Plain data: the server reads no
 * collision files for it.
 */
class dNavFootprints {
public:
	// A shape in the asset's own space (before the object's scale, rotation and position)
	using Shape = dNavObstacleShape;

	struct LotEntry {
		std::string asset;
		// The physics component the asset is from: 3 simple, 40 phantom, 20 rigid body phantom
		int32_t componentType = 0;
	};

	// Reads the file; false (and nothing kept) when it can't be read
	bool Load(const std::filesystem::path& path);

	// An asset name as the footprints key it: lower case, '/' separators, no repeated or leading '/'
	static std::string NormalizeAssetName(std::string_view name);

	// The shapes of an asset (any spelling of its name), nullptr when it has none
	const std::vector<Shape>* GetAssetShapes(std::string_view asset) const;
	// The physics asset of a LOT, nullptr when it has no row
	const LotEntry* GetLot(int32_t lot) const;

	size_t GetAssetCount() const { return m_Assets.size(); }
	size_t GetLotCount() const { return m_Lots.size(); }

	// Adds an asset's shapes (tests)
	void AddAsset(std::string_view asset, std::vector<Shape> shapes);
	void AddLot(int32_t lot, std::string_view asset, int32_t componentType);

	/**
	 * The shapes of an object placed at position with this rotation and (uniform) scale: each center turned and moved
	 * with the object, sizes scaled, and the object's turn about the vertical axis added to each box's yaw (a tilted
	 * object keeps only that part of its rotation).
	 */
	static std::vector<dNavObstacleShape> Place(const std::vector<Shape>& shapes, const NiPoint3& position, const NiQuaternion& rotation, float scale);

	// A rotation's turn about +Y in the boxes' convention (the turned x axis is (cos yaw, 0, -sin yaw))
	static float YawOf(const NiQuaternion& rotation);

private:
	std::unordered_map<std::string, std::vector<Shape>> m_Assets;
	std::unordered_map<int32_t, LotEntry> m_Lots;
};
