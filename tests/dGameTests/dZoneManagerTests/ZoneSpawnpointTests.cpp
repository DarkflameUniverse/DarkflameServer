#include "GameDependencies.h"

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

#include "AssetManager.h"
#include "CDClientDatabase.h"
#include "CDZoneTableTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Zone.h"
#include "dZMCommon.h"
#include "dZoneManager.h"
#include "../../TestTempDir.h"

// The zone table's storage (CDZoneTableTable.cpp), to add the test zone
namespace CDZoneTableTable {
	extern Table entries;
}

namespace {
	template<typename T>
	void Write(std::ostream& stream, const T& value) {
		stream.write(reinterpret_cast<const char*>(&value), sizeof(T));
	}

	void WriteFloats(std::ostream& stream, std::initializer_list<float> values) {
		for (const float value : values) Write(stream, value);
	}

	void WriteString8(std::ostream& stream, const std::string& value) {
		Write<uint8_t>(stream, static_cast<uint8_t>(value.size()));
		stream.write(value.data(), value.size());
	}

	void WriteString32(std::ostream& stream, const std::string& value) {
		Write<uint32_t>(stream, static_cast<uint32_t>(value.size()));
		stream.write(value.data(), value.size());
	}

	// A zone file with the given scenes (IDs 0, 1, ... in layer 0) and no transitions or paths. From version 38 on it
	// has the spawn point (100, 200, 300)
	std::string WriteZone(uint32_t version, const std::vector<std::string>& scenes) {
		std::ostringstream stream;
		Write(stream, version);
		if (version >= 36) Write<uint32_t>(stream, 1); // revision
		Write<uint32_t>(stream, 1); // world ID
		if (version >= 38) {
			WriteFloats(stream, { 100.0f, 200.0f, 300.0f });
			WriteFloats(stream, { 1.0f, 0.0f, 0.0f, 0.0f }); // w, x, y, z
		}
		if (version >= 37) Write<uint32_t>(stream, static_cast<uint32_t>(scenes.size()));
		else Write<uint8_t>(stream, static_cast<uint8_t>(scenes.size()));
		for (uint32_t i = 0; i < scenes.size(); ++i) {
			WriteString8(stream, scenes[i]);
			if (version >= 33) {
				Write(stream, i); // scene ID
				Write<uint32_t>(stream, 0); // layer
				WriteString8(stream, scenes[i]);
				if (version == 33) WriteFloats(stream, { 0.0f, 0.0f, 0.0f, 0.0f });
				for (const uint8_t color : { 1, 2, 3 }) Write(stream, color);
			}
		}
		Write<uint8_t>(stream, 0); // boundary lines
		WriteString8(stream, "test.raw");
		if (version > 30) {
			WriteString8(stream, "Test Zone");
			WriteString8(stream, "A zone for tests");
		}
		if (version >= 32) Write<uint32_t>(stream, 0); // transitions
		if (version >= 35) {
			Write<uint32_t>(stream, 8); // path chunk length
			Write<uint32_t>(stream, 1); // path chunk version
			Write<uint32_t>(stream, 0); // paths
		}
		return stream.str();
	}

	struct TestObject {
		LOT lot;
		NiPoint3 position;
	};

	// A scene file from before chunks, with the given spawn point in its lighting (version 33 to 41; a version 30 to 32
	// file has a position only) and objects
	std::string WriteFlatLevel(uint32_t version, const NiPoint3& spawn, std::initializer_list<float> rotation, const std::vector<TestObject>& objects = {}) {
		std::ostringstream stream;
		Write<uint16_t>(stream, static_cast<uint16_t>(version));
		Write<uint16_t>(stream, 0);
		if (version >= 32) Write<uint8_t>(stream, 1); // no editor settings
		if (version > 36) Write<uint32_t>(stream, 5); // revision
		if (version >= 45) Write(stream, 10.0f); // blend time
		WriteFloats(stream, { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f }); // ambient, specular, upper hemisphere
		WriteFloats(stream, { 10.0f, 20.0f, 30.0f }); // light position
		if (version >= 31) {
			if (version < 39) WriteFloats(stream, { 50.0f, 60.0f });
			else {
				for (int i = 0; i < 12; ++i) Write(stream, 1.0f);
				if (version >= 40) Write<uint32_t>(stream, 0); // cull settings
			}
			WriteFloats(stream, { 0.25f, 0.5f, 0.75f }); // fog colour
		}
		if (version >= 36) WriteFloats(stream, { 1.0f, 0.5f, 0.0f }); // directional
		if (version < 42) {
			WriteFloats(stream, { spawn.x, spawn.y, spawn.z });
			if (version >= 33) WriteFloats(stream, rotation);
		}
		WriteString32(stream, "mesh/env/sky.nif");
		if (version >= 34) for (int i = 0; i < 5; ++i) WriteString32(stream, "");
		Write<uint32_t>(stream, static_cast<uint32_t>(objects.size()));
		LWOOBJID id = 1000;
		for (const auto& object : objects) {
			Write(stream, id++);
			Write(stream, object.lot);
			if (version >= 38) Write<int32_t>(stream, 1); // node type
			if (version >= 32) Write<uint32_t>(stream, 0); // glom ID
			WriteFloats(stream, { object.position.x, object.position.y, object.position.z });
			WriteFloats(stream, { 1.0f, 0.0f, 0.0f, 0.0f });
			Write(stream, 1.0f); // scale
			Write<uint32_t>(stream, 0); // config
			if (version >= 7) Write<uint32_t>(stream, 0); // render techniques
		}
		if (version >= 5) {
			Write<uint32_t>(stream, 0); // sounds
			Write<uint32_t>(stream, 0); // particles
		}
		return stream.str();
	}
}

// Loads a written zone and its scene files through the zone manager, as a world does
class ZoneSpawnpointTest : public GameDependenciesTest {
protected:
	static constexpr LWOMAPID TEST_MAP = 9994;
	TestTempDir m_Temp{ "zone_spawnpoint" };
	std::filesystem::path dir;
	Entity* zoneControl = nullptr;

	void SetUp() override {
		SetUpDependencies();
		// Objects are made from an empty CDClient: no components of their own
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		const auto root = m_Temp.Path();
		dir = root / "res" / "maps" / "testzone";
		std::filesystem::create_directories(dir);
		std::ofstream(root / "res" / "CDServer.sqlite").close(); // marks an unpacked client
		Game::assetManager = new AssetManager(root);

		CDZoneTable zone{};
		zone.zoneID = TEST_MAP;
		zone.zoneName = "testzone/test.luz";
		CDZoneTableTable::entries[TEST_MAP] = zone;

		EntityInfo info{};
		info.lot = 2365;
		zoneControl = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 0x3FFF'FFFFFFFELL);
		Game::zoneManager->_setZoneControlObject(zoneControl);
	}

	void TearDown() override {
		Game::zoneManager->_setZoneControlObject(nullptr);
		CDZoneTableTable::entries.erase(TEST_MAP);
		delete Game::assetManager;
		Game::assetManager = nullptr;
		TearDownDependencies();
	}

	void WriteFile(const std::string& name, const std::string& data) const {
		std::ofstream(dir / name, std::ios::binary).write(data.data(), data.size());
	}

	Zone* Load(uint32_t luzVersion, const std::vector<std::string>& scenes) const {
		WriteFile("test.luz", WriteZone(luzVersion, scenes));
		Game::zoneManager->LoadZone(LWOZONEID(TEST_MAP, 0, 0));
		Zone* zone = Game::zoneManager->GetZoneMut();
		zone->LoadZoneIntoMemory();
		zone->LoadLevelsIntoMemory();
		return zone;
	}
};

// Each scene file's spawn point replaces the zone's as the scenes load, in scene ID order, so the last one gives it; a
// scene's spawn point at the origin with no rotation is none, as in the client
TEST_F(ZoneSpawnpointTest, OldZoneSpawnsAtTheLastSceneSpawnPoint) {
	for (const uint32_t version : { 33u, 35u, 36u, 37u }) {
		WriteFile("a.lvl", WriteFlatLevel(40, NiPoint3(9.0f, 9.0f, 9.0f), { 1.0f, 0.0f, 0.0f, 0.0f }));
		WriteFile("b.lvl", WriteFlatLevel(36, NiPoint3(82.7f, 12.7f, -192.3f), { 0.0f, 0.0f, 1.0f, 0.0f }));
		WriteFile("c.lvl", WriteFlatLevel(39, NiPoint3(0.0f, 0.0f, 0.0f), { 1.0f, 0.0f, 0.0f, 0.0f }));
		const Zone* zone = Load(version, { "a.lvl", "b.lvl", "c.lvl" });
		EXPECT_TRUE(zone->HasLevelSpawnpoint()) << version;
		EXPECT_EQ(zone->GetSpawnPos(), NiPoint3(82.7f, 12.7f, -192.3f)) << version;
		EXPECT_FLOAT_EQ(zone->GetSpawnRot().y, 1.0f) << version;
		EXPECT_FLOAT_EQ(zone->GetSpawnRot().w, 0.0f) << version;
	}
}

// A scene at the origin with a rotation is a spawn point
TEST_F(ZoneSpawnpointTest, OriginWithARotationIsASpawnPoint) {
	WriteFile("a.lvl", WriteFlatLevel(36, NiPoint3(0.0f, 0.0f, 0.0f), { 0.0f, 0.0f, 1.0f, 0.0f }));
	const Zone* zone = Load(35, { "a.lvl" });
	EXPECT_TRUE(zone->HasLevelSpawnpoint());
	EXPECT_FLOAT_EQ(zone->GetSpawnRot().y, 1.0f);
}

// Before version 33 the scene file's position isn't the spawn point: the client uses a fixed one
TEST_F(ZoneSpawnpointTest, OldestScenesGiveTheFixedSpawnPoint) {
	WriteFile("a.lvl", WriteFlatLevel(32, NiPoint3(5.0f, 6.0f, 7.0f), {}));
	const Zone* zone = Load(30, { "a.lvl" });
	EXPECT_EQ(zone->GetSpawnPos(), NiPoint3(347.0f, 284.0f, -325.0f));
	EXPECT_FLOAT_EQ(zone->GetSpawnRot().y, 0.23979919f);
}

// A zone file's own spawn point is replaced by an older scene file's, as in the client; a newer scene file has none
TEST_F(ZoneSpawnpointTest, OlderSceneFileReplacesTheZoneFileSpawnPoint) {
	for (const uint32_t version : { 38u, 41u }) {
		WriteFile("a.lvl", WriteFlatLevel(41, NiPoint3(1.0f, 2.0f, 3.0f), { 1.0f, 0.0f, 0.0f, 0.0f }));
		const Zone* older = Load(version, { "a.lvl" });
		EXPECT_TRUE(older->HasLevelSpawnpoint()) << version;
		EXPECT_EQ(older->GetSpawnPos(), NiPoint3(1.0f, 2.0f, 3.0f)) << version;

		WriteFile("a.lvl", WriteFlatLevel(42, NiPoint3(), {}));
		const Zone* newer = Load(version, { "a.lvl" });
		EXPECT_FALSE(newer->HasLevelSpawnpoint()) << version;
		EXPECT_EQ(newer->GetSpawnPos(), NiPoint3(100.0f, 200.0f, 300.0f)) << version;
	}
}

// Scene files from version 42 on have no spawn point; nor does a zone whose scenes are all at the origin
TEST_F(ZoneSpawnpointTest, NoSpawnPointWithoutOne) {
	WriteFile("a.lvl", WriteFlatLevel(42, NiPoint3(), {}));
	WriteFile("b.lvl", WriteFlatLevel(39, NiPoint3(0.0f, 0.0f, 0.0f), { 1.0f, 0.0f, 0.0f, 0.0f }));
	const Zone* zone = Load(36, { "a.lvl", "b.lvl" });
	EXPECT_FALSE(zone->HasLevelSpawnpoint());
	EXPECT_EQ(zone->GetSpawnPos(), NiPoint3Constant::ZERO);
}

// A player start marker among the objects still moves the spawn point
TEST_F(ZoneSpawnpointTest, PlayerStartMarkerMovesIt) {
	WriteFile("a.lvl", WriteFlatLevel(39, NiPoint3(1.0f, 2.0f, 3.0f), { 1.0f, 0.0f, 0.0f, 0.0f }, { { LOT_MARKER_PLAYER_START, NiPoint3(4.0f, 5.0f, 6.0f) } }));
	const Zone* zone = Load(36, { "a.lvl" });
	EXPECT_EQ(zone->GetSpawnPos(), NiPoint3(4.0f, 5.0f, 6.0f));
}
