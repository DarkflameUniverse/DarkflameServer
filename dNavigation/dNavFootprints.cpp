#include "dNavFootprints.h"

#include <cctype>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Game.h"
#include "Logger.h"
#include "sqlite3.h"

namespace {
	struct Statement {
		sqlite3_stmt* stmt = nullptr;
		~Statement() { if (stmt) sqlite3_finalize(stmt); }
	};

	struct Database {
		sqlite3* db = nullptr;
		~Database() { if (db) sqlite3_close(db); }
	};

	std::string ColumnText(sqlite3_stmt* stmt, const int column) {
		const auto* const text = sqlite3_column_text(stmt, column);
		return text ? std::string(reinterpret_cast<const char*>(text)) : std::string();
	}

	float ColumnFloat(sqlite3_stmt* stmt, const int column) {
		return static_cast<float>(sqlite3_column_double(stmt, column));
	}
}

std::string dNavFootprints::NormalizeAssetName(const std::string_view name) {
	std::string out;
	out.reserve(name.size());
	for (const char c : name) {
		const char lower = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		if (lower == '/' && (out.empty() || out.back() == '/')) continue;
		out.push_back(lower);
	}
	return out;
}

bool dNavFootprints::Load(const std::filesystem::path& path) {
	m_Assets.clear();
	m_Lots.clear();

	Database database;
	if (sqlite3_open_v2(path.string().c_str(), &database.db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
		LOG("Couldn't open the navmesh obstacle footprints %s", path.string().c_str());
		return false;
	}

	{
		Statement shapes;
		if (sqlite3_prepare_v2(database.db, "SELECT asset, kind, cx, cy, cz, hx, hy, hz, yaw, radius, height FROM shapes ORDER BY asset, idx", -1, &shapes.stmt, nullptr) != SQLITE_OK) {
			LOG("The navmesh obstacle footprints %s have no shapes table", path.string().c_str());
			return false;
		}
		while (sqlite3_step(shapes.stmt) == SQLITE_ROW) {
			const auto asset = NormalizeAssetName(ColumnText(shapes.stmt, 0));
			const auto kind = ColumnText(shapes.stmt, 1);
			const NiPoint3 center{ ColumnFloat(shapes.stmt, 2), ColumnFloat(shapes.stmt, 3), ColumnFloat(shapes.stmt, 4) };
			if (kind == "box") {
				const NiPoint3 half{ ColumnFloat(shapes.stmt, 5), ColumnFloat(shapes.stmt, 6), ColumnFloat(shapes.stmt, 7) };
				m_Assets[asset].push_back(Shape::Box(center, half, ColumnFloat(shapes.stmt, 8)));
			} else if (kind == "cylinder") {
				m_Assets[asset].push_back(Shape::Cylinder(center, ColumnFloat(shapes.stmt, 9), ColumnFloat(shapes.stmt, 10)));
			}
		}
	}

	{
		Statement lots;
		if (sqlite3_prepare_v2(database.db, "SELECT lot, asset, component_type FROM lots", -1, &lots.stmt, nullptr) != SQLITE_OK) {
			LOG("The navmesh obstacle footprints %s have no lots table", path.string().c_str());
			m_Assets.clear();
			return false;
		}
		while (sqlite3_step(lots.stmt) == SQLITE_ROW) {
			auto& entry = m_Lots[sqlite3_column_int(lots.stmt, 0)];
			entry.asset = NormalizeAssetName(ColumnText(lots.stmt, 1));
			entry.componentType = sqlite3_column_int(lots.stmt, 2);
		}
	}

	return true;
}

const std::vector<dNavFootprints::Shape>* dNavFootprints::GetAssetShapes(const std::string_view asset) const {
	const auto it = m_Assets.find(NormalizeAssetName(asset));
	return it == m_Assets.end() || it->second.empty() ? nullptr : &it->second;
}

const dNavFootprints::LotEntry* dNavFootprints::GetLot(const int32_t lot) const {
	const auto it = m_Lots.find(lot);
	return it == m_Lots.end() ? nullptr : &it->second;
}

void dNavFootprints::AddAsset(const std::string_view asset, std::vector<Shape> shapes) {
	m_Assets[NormalizeAssetName(asset)] = std::move(shapes);
}

void dNavFootprints::AddLot(const int32_t lot, const std::string_view asset, const int32_t componentType) {
	m_Lots[lot] = LotEntry{ NormalizeAssetName(asset), componentType };
}

float dNavFootprints::YawOf(const NiQuaternion& rotation) {
	// The turned x axis gives the yaw, unless the object is tilted so far that it points up; then the turned z axis
	const glm::vec3 x = rotation * glm::vec3(1.0f, 0.0f, 0.0f);
	const glm::vec3 z = rotation * glm::vec3(0.0f, 0.0f, 1.0f);
	if (x.x * x.x + x.z * x.z >= z.x * z.x + z.z * z.z) return std::atan2(-x.z, x.x);
	return std::atan2(z.x, z.z);
}

std::vector<dNavObstacleShape> dNavFootprints::Place(const std::vector<Shape>& shapes, const NiPoint3& position, const NiQuaternion& rotation, const float scale) {
	std::vector<dNavObstacleShape> placed;
	placed.reserve(shapes.size());
	const float yaw = YawOf(rotation);
	for (const auto& shape : shapes) {
		const glm::vec3 local{ shape.center.x * scale, shape.center.y * scale, shape.center.z * scale };
		const glm::vec3 turned = rotation * local;
		const NiPoint3 center{ position.x + turned.x, position.y + turned.y, position.z + turned.z };
		if (shape.kind == Shape::eKind::CYLINDER) {
			placed.push_back(Shape::Cylinder(center, shape.radius * scale, shape.height * scale));
		} else {
			placed.push_back(Shape::Box(center, shape.halfExtents * scale, shape.yaw + yaw));
		}
	}
	return placed;
}
