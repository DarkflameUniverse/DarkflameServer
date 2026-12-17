// A property's boundary path sits on the ground: the client's build ceiling is the path's lowest point plus
// maxBuildHeight, so the server moves each point to the navmesh ground under it before sending it
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "NavMeshTestUtils.h"
#include "PropertyBounds.h"
#include "PropertyManagementComponent.h"
#include "CDClientDatabase.h"
#include "GeneralUtils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
	// Inside on the positive side of every edge, as the client wants it
	const std::vector<NiPoint3> SQUARE{ { -10.0f, 200.0f, -10.0f }, { 10.0f, 202.0f, -10.0f }, { 10.0f, 200.0f, 10.0f }, { -10.0f, 201.0f, 10.0f } };
}

TEST(PropertyPathGround, SnapMovesEveryPointToItsGround) {
	const auto snapped = PropertyBounds::SnapPathToGround(SQUARE, [](const NiPoint3& point) -> std::optional<float> {
		return point.x * 0.5f + 455.0f; // a slope
	});
	ASSERT_EQ(snapped.size(), SQUARE.size());
	for (size_t i = 0; i < SQUARE.size(); i++) {
		EXPECT_FLOAT_EQ(snapped[i].x, SQUARE[i].x);
		EXPECT_FLOAT_EQ(snapped[i].z, SQUARE[i].z);
		EXPECT_FLOAT_EQ(snapped[i].y, SQUARE[i].x * 0.5f + 455.0f);
	}
}

TEST(PropertyPathGround, PointsWithoutGroundTakeTheLowestGround) {
	// Ground under the points with x < 0 only, at 455 and 450: the others must not keep their guessed 200
	const auto snapped = PropertyBounds::SnapPathToGround(SQUARE, [](const NiPoint3& point) -> std::optional<float> {
		if (point.x > 0.0f) return std::nullopt;
		return point.z < 0.0f ? 450.0f : 455.0f;
	});
	EXPECT_FLOAT_EQ(snapped[0].y, 450.0f);
	EXPECT_FLOAT_EQ(snapped[1].y, 450.0f);
	EXPECT_FLOAT_EQ(snapped[2].y, 450.0f);
	EXPECT_FLOAT_EQ(snapped[3].y, 455.0f);
}

TEST(PropertyPathGround, PathOnTheGroundIsKept) {
	// Every point within the tolerance of its ground: the authored heights stay, exactly
	const auto snapped = PropertyBounds::SnapPathToGround(SQUARE, [](const NiPoint3& point) -> std::optional<float> {
		return point.y + (point.x > 0.0f ? PropertyBounds::GROUND_TOLERANCE : -PropertyBounds::GROUND_TOLERANCE);
	});
	for (size_t i = 0; i < SQUARE.size(); i++) EXPECT_EQ(snapped[i].y, SQUARE[i].y);
	// One point off its ground is enough to ground them all
	const auto moved = PropertyBounds::SnapPathToGround(SQUARE, [](const NiPoint3& point) -> std::optional<float> {
		return point.x > 0.0f && point.z > 0.0f ? 190.0f : point.y;
	});
	EXPECT_FLOAT_EQ(moved[2].y, 190.0f);
	EXPECT_FLOAT_EQ(moved[1].y, 202.0f);
}

TEST(PropertyPathGround, NoGroundAnywhereKeepsThePath) {
	const auto snapped = PropertyBounds::SnapPathToGround(SQUARE, [](const NiPoint3&) { return std::optional<float>{}; });
	for (size_t i = 0; i < SQUARE.size(); i++) EXPECT_EQ(snapped[i].y, SQUARE[i].y);
}

TEST(PropertyPathGround, NoGroundQueryKeepsThePath) {
	const auto snapped = PropertyBounds::SnapPathToGround(SQUARE, nullptr);
	for (size_t i = 0; i < SQUARE.size(); i++) EXPECT_FLOAT_EQ(snapped[i].y, SQUARE[i].y);
	EXPECT_TRUE(PropertyBounds::SnapPathToGround({}, [](const NiPoint3&) { return std::optional<float>(1.0f); }).empty());
}

TEST(PropertyPathGround, NavMeshGroundHeight) {
	dNavMesh navMesh(NavMeshTestUtils::MakeFlatMesh(50.0f));
	ASSERT_TRUE(navMesh.IsNavmeshLoaded());
	// Far above and below the floor at y = 0, within the search height
	EXPECT_NEAR(navMesh.GetGroundHeight({ 5.0f, 200.0f, 5.0f }, 512.0f).value_or(-1.0f), 0.0f, 0.5f);
	EXPECT_NEAR(navMesh.GetGroundHeight({ 5.0f, -300.0f, 5.0f }, 512.0f).value_or(-1.0f), 0.0f, 0.5f);
	// Out of reach, or beside the mesh: no ground
	EXPECT_FALSE(navMesh.GetGroundHeight({ 5.0f, 200.0f, 5.0f }, 32.0f).has_value());
	EXPECT_FALSE(navMesh.GetGroundHeight({ 80.0f, 0.0f, 5.0f }, 512.0f).has_value());
	// No mesh
	dNavMesh empty(nullptr);
	EXPECT_FALSE(empty.GetGroundHeight({ 0.0f, 0.0f, 0.0f }, 512.0f).has_value());
}

TEST(PropertyPathGround, GroundPathOnANavMesh) {
	dNavMesh navMesh(NavMeshTestUtils::MakeFlatMesh(50.0f));
	// The guessed y 200 of an imported plot drops to the floor, the corner beside the mesh with the rest
	auto path = SQUARE;
	path.insert(path.begin() + 2, { 80.0f, 200.0f, 0.0f });
	const auto grounded = PropertyManagementComponent::GroundPath(path, &navMesh);
	ASSERT_EQ(grounded.size(), path.size());
	for (const auto& point : grounded) EXPECT_NEAR(point.y, 0.0f, 0.5f);

	// The build ceiling the client works out follows: lowest point 0 + maxBuildHeight 128
	EXPECT_TRUE(PropertyBounds::IsPositionInside({ 0.0f, 100.0f, 0.0f }, grounded, 128.0f));
	EXPECT_FALSE(PropertyBounds::IsPositionInside({ 0.0f, 300.0f, 0.0f }, grounded, 128.0f));
	// Unsnapped, the guessed path put the ceiling up at 328 and let a model float at 300
	EXPECT_TRUE(PropertyBounds::IsPositionInside({ 0.0f, 300.0f, 0.0f }, path, 128.0f));

	// Without a navmesh the path is unchanged
	const auto unchanged = PropertyManagementComponent::GroundPath(path, nullptr);
	for (size_t i = 0; i < path.size(); i++) EXPECT_FLOAT_EQ(unchanged[i].y, path[i].y);
}

// Every PropertyTemplate path against its zone's real navmesh, when both are around: DLU_NAVMESH_DIR is a navmeshes
// folder and DLU_CDSERVER_SQLITE a CDServer.sqlite (default: the source tree's build/resServer/CDServer.sqlite).
// The stock plots are drawn on the ground, so grounding them must not move them (more than the navmesh's own error).
// Loading a zone's navmesh logs, as a world does
class PropertyPathGroundZones : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(PropertyPathGroundZones, StockPathsAlreadyOnTheGround) {
	const char* dir = std::getenv("DLU_NAVMESH_DIR");
	if (!dir) GTEST_SKIP() << "Set DLU_NAVMESH_DIR to a navmeshes folder";
	std::string sqlitePath = std::string(PROJECT_SOURCE_DIR) + "/build/resServer/CDServer.sqlite";
	if (const char* env = std::getenv("DLU_CDSERVER_SQLITE")) sqlitePath = env;
	if (!std::filesystem::exists(sqlitePath)) GTEST_SKIP() << "No CDServer.sqlite at " << sqlitePath;
	CDClientDatabase::Connect(sqlitePath);
	CDClientDatabase::ExecuteDML("PRAGMA query_only = ON;");

	// The live property zones (AG, NS, FV and the others with a plot) must stay where they are
	const std::vector<uint32_t> stock{ 1102, 1150, 1151, 1250, 1251, 1350, 1402, 1450 };
	constexpr float TOLERANCE = PropertyBounds::GROUND_TOLERANCE;
	std::map<uint32_t, std::unique_ptr<dNavMesh>> meshes;
	auto query = CDClientDatabase::ExecuteQuery("SELECT id, mapID, path FROM PropertyTemplate ORDER BY mapID, id;");
	while (!query.eof()) {
		const auto id = query.getIntField(0);
		const auto mapId = static_cast<uint32_t>(query.getIntField(1));
		const std::string text = query.getStringField(2);
		query.nextRow();
		const auto file = std::filesystem::path(dir) / (std::to_string(mapId) + ".bin");
		if (!std::filesystem::exists(file)) continue;
		auto& mesh = meshes[mapId];
		// As a world loads it: the tile cache set when there is one, else the plain navmesh
		if (!mesh) mesh = std::make_unique<dNavMesh>(mapId, std::filesystem::path(dir), dNavMesh::eTileCacheMode::WHEN_PRESENT);
		if (!mesh->IsNavmeshLoaded()) continue;

		std::vector<float> values;
		for (const auto& word : GeneralUtils::SplitString(text, ' ')) {
			if (const auto value = GeneralUtils::TryParse<float>(word)) values.push_back(value.value());
		}
		std::vector<NiPoint3> path;
		for (size_t i = 0; i + 2 < values.size(); i += 3) path.emplace_back(values[i], values[i + 1], values[i + 2]);
		if (path.empty()) continue;

		const auto grounded = PropertyManagementComponent::GroundPath(path, mesh.get());
		float worst = 0.0f;
		float sum = 0.0f;
		size_t moved = 0;
		size_t found = 0;
		// How far each point is from the ground under it (points with ground only)
		for (const auto& point : path) {
			const auto ground = mesh->GetGroundHeight(point, PropertyManagementComponent::GROUND_SEARCH_HEIGHT);
			if (!ground) continue;
			found++;
			const auto delta = ground.value() - point.y;
			if (std::fabs(delta) > std::fabs(worst)) worst = delta;
			if (std::fabs(delta) > TOLERANCE) moved++;
			sum += delta;
		}
		const auto lowest = [](const std::vector<NiPoint3>& points) {
			return std::min_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.y < b.y; })->y;
		};
		std::cout << "template " << id << " map " << mapId << ": " << path.size() << " points, " << found << " with ground, mean dy "
			<< (found ? sum / found : 0.0f) << ", worst dy " << worst << ", " << moved << " off by > " << TOLERANCE << ", lowest " << lowest(path)
			<< " -> " << lowest(grounded) << std::endl;
		if (std::find(stock.begin(), stock.end(), mapId) != stock.end()) {
			// Stock: kept exactly as authored
			for (size_t i = 0; i < path.size(); i++) EXPECT_EQ(grounded[i].y, path[i].y) << "template " << id << " map " << mapId;
		}
	}
}

// The ground query works on a zone's tile cache set as on its plain navmesh (DLU_TCBIN_DIR: a folder with both, e.g.
// 1100.bin and 1100.tcbin): every height it gives is a surface there (asking again just above it gives it back). The
// two are separate bakes, so how often they agree is only printed.
TEST_F(PropertyPathGroundZones, TileCacheGroundQuery) {
	const char* dir = std::getenv("DLU_TCBIN_DIR");
	if (!dir) GTEST_SKIP() << "Set DLU_TCBIN_DIR to a navmeshes folder with .tcbin sets";
	size_t zones = 0;
	for (const uint32_t zone : { 1100u, 1200u, 1400u }) {
		const std::filesystem::path folder(dir);
		if (!std::filesystem::exists(folder / (std::to_string(zone) + ".tcbin"))) continue;
		dNavMesh plain(dNavMesh::ReadFile((folder / (std::to_string(zone) + ".bin")).string()));
		dNavMesh tiled(zone, folder, dNavMesh::eTileCacheMode::WHEN_PRESENT);
		if (!tiled.IsNavmeshLoaded()) continue;
		zones++;
		size_t found = 0;
		size_t surface = 0;
		size_t both = 0;
		size_t agree = 0;
		for (float x = -1000.0f; x <= 1000.0f; x += 25.0f) {
			for (float z = -1000.0f; z <= 1000.0f; z += 25.0f) {
				const auto ground = tiled.GetGroundHeight({ x, 300.0f, z }, 1000.0f);
				if (!ground) continue;
				found++;
				const auto again = tiled.GetGroundHeight({ x, ground.value() + 0.5f, z }, 2.0f);
				if (again && std::fabs(again.value() - ground.value()) <= 0.5f) surface++;
				if (const auto other = plain.GetGroundHeight({ x, 300.0f, z }, 1000.0f)) {
					both++;
					if (std::fabs(other.value() - ground.value()) <= PropertyBounds::GROUND_TOLERANCE) agree++;
				}
			}
		}
		std::cout << "zone " << zone << ": tile cache ground at " << found << " points, " << surface << " confirmed; " << both
			<< " with ground on the plain navmesh too, " << agree << " within " << PropertyBounds::GROUND_TOLERANCE << std::endl;
		EXPECT_GT(found, 0u) << zone;
		EXPECT_EQ(surface, found) << zone;
	}
	if (zones == 0) GTEST_SKIP() << "No zone with a .tcbin in " << dir;
}
