#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "dCommonDependencies.h"
#include "LevelFile.h"
#include "MD5.h"
#include "Raw.h"
#include "Sd0.h"
#include "ZoneFile.h"
#include "ZonePublish.h"

/**
 * Reads every zone (.luz), scene (.lvl) and terrain (.raw) file of the clients on disk: each must read in full, as it
 * does in the client. The clients are
 * looked for in DLU_CLIENTS_DIR (set it in the environment, or configure with -DDLU_CLIENTS_DIR=<folder>); the tests are
 * skipped when it isn't set or holds no clients.
 */

namespace {
	std::filesystem::path ClientsDir() {
		if (const char* dir = std::getenv("DLU_CLIENTS_DIR")) return dir;
		return {};
	}

	// Files on disk that are damaged themselves, not misread, by the MD5 of their bytes (only checked for a file that
	// does not read)
	const std::set<std::string> DAMAGED_FILES = {
		"72895c754d511a92335abae03400ac0b", // a scene file that claims 81 objects but ends after the first (the client would read past its end)
		// Version 30 terrain files with a width x width scene map per chunk, where the client reads one byte (RAWReadSceneMap)
		// and so misreads every chunk after the first
		"4a0a298889a5328a5622fe02fb82e9ef",
		"cc424f50fd0388ce3902ae2a597e8a06",
		"4db9d07aa298a313cd277300aaac1691",
		"b43624b9d42311bc41765082bb2da60a",
		"c8d496250bd438ebcf934a40d73bf675",
		"e613163197144246e086851452e2550b",
	};

	bool IsDamaged(const std::filesystem::path& path) {
		// Read in one go: byte by byte through stream iterators took most of the time of these tests over thousands of files
		std::error_code error;
		std::string bytes(std::filesystem::file_size(path, error), '\0');
		std::ifstream file(path, std::ios::binary);
		file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		return DAMAGED_FILES.contains(MD5(bytes).hexdigest());
	}

	// The clients' tree is walked once for all of the tests (it holds hundreds of thousands of files): the files of each
	// extension, sorted
	std::vector<std::filesystem::path> FilesWithExtension(const std::string& extension) {
		static const std::map<std::string, std::vector<std::filesystem::path>> byExtension = [] {
			std::map<std::string, std::vector<std::filesystem::path>> found;
			for (const auto* wanted : { ".luz", ".lvl", ".raw", ".lutriggers" }) found[wanted];
			const auto dir = ClientsDir();
			std::error_code error;
			if (dir.empty() || !std::filesystem::is_directory(dir, error)) return found;
			const auto options = std::filesystem::directory_options::skip_permission_denied;
			for (auto it = std::filesystem::recursive_directory_iterator(dir, options, error); !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
				auto fileExtension = it->path().extension().string();
				std::ranges::transform(fileExtension, fileExtension.begin(), ::tolower);
				const auto list = found.find(fileExtension);
				if (list == found.end()) continue;
				// An empty file is not one the client can read either
				if (!it->is_regular_file(error) || it->file_size(error) == 0) continue;
				list->second.push_back(it->path());
			}
			for (auto& [_, files] : found) std::ranges::sort(files);
			return found;
		}();
		const auto list = byExtension.find(extension);
		return list == byExtension.end() ? std::vector<std::filesystem::path>{} : list->second;
	}

	// The file's bytes, uncompressed when it is sd0. Some clients' loose sd0 files hold what followed the file in its
	// pack: the file is the first sd0 stream, up to the first chunk that does not fit
	std::string Contents(const std::filesystem::path& path) {
		std::error_code error;
		std::string data(std::filesystem::file_size(path, error), '\0');
		std::ifstream file(path, std::ios::binary);
		file.read(data.data(), static_cast<std::streamsize>(data.size()));
		if (!data.starts_with(std::string(Sd0::SD0_HEADER, 5))) return data;
		size_t end = 5;
		while (end + 4 <= data.size()) {
			uint32_t size = 0;
			std::memcpy(&size, data.data() + end, sizeof(size));
			if (size > data.size() - end - 4) break;
			end += 4 + size;
		}
		std::istringstream compressed(data.substr(0, end));
		return Sd0(compressed).GetAsStringUncompressed();
	}

	// A file in `dir` by its name, whatever its case (zone files name their terrain in any case)
	std::optional<std::filesystem::path> FindFile(const std::filesystem::path& dir, const std::string& name) {
		auto lower = [](std::string text) { std::ranges::transform(text, text.begin(), ::tolower); return text; };
		std::error_code error;
		for (const auto& entry : std::filesystem::directory_iterator(dir, error)) {
			if (lower(entry.path().filename().string()) == lower(name)) return entry.path();
		}
		return std::nullopt;
	}
}

// The readers log what they skip
class ClientZoneFilesTests : public dCommonDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); Game::logger = nullptr; }
};

TEST_F(ClientZoneFilesTests, EveryZoneFileReads) {
	const auto files = FilesWithExtension(".luz");
	if (files.empty()) GTEST_SKIP() << "No client zone files under " << ClientsDir();

	for (const auto& path : files) {
		std::istringstream stream(Contents(path));
		ZoneFile zone;
		bool threw = false;
		try { zone.Read(stream); } catch (const std::runtime_error&) { threw = true; }
		if ((threw || stream.fail() || zone.scenes.empty()) && IsDamaged(path)) continue;
		EXPECT_FALSE(threw) << path;
		EXPECT_FALSE(stream.fail()) << path;
		EXPECT_FALSE(zone.scenes.empty()) << path;
	}
}

// The terrain of every zone of version 30 or newer (older zones have terrain of an older format the server does not
// read, see Zone::LoadSceneMap)
TEST_F(ClientZoneFilesTests, EveryTerrainFileReads) {
	const auto files = FilesWithExtension(".luz");
	if (files.empty()) GTEST_SKIP() << "No client zone files under " << ClientsDir();

	// Many clients ship the same terrain; each is read once (by its name and size)
	std::set<std::pair<std::string, uintmax_t>> read;
	for (const auto& path : files) {
		std::istringstream stream(Contents(path));
		ZoneFile zone;
		zone.ReadHeader(stream);
		if (zone.fileFormatVersion < ZoneFile::FileFormatVersion::PrePreAlpha || zone.zoneRawPath.empty()) continue;
		const auto rawPath = FindFile(path.parent_path(), zone.zoneRawPath);
		if (!rawPath) continue; // not shipped with the zone
		std::error_code error;
		auto name = rawPath->filename().string();
		std::ranges::transform(name, name.begin(), ::tolower);
		if (!read.insert({ name, std::filesystem::file_size(*rawPath, error) }).second) continue;
		std::istringstream rawStream(Contents(*rawPath));
		Raw::Raw raw;
		EXPECT_TRUE(Raw::ReadRaw(rawStream, raw) || IsDamaged(*rawPath)) << *rawPath;
	}
}

TEST_F(ClientZoneFilesTests, EverySceneFileReads) {
	const auto files = FilesWithExtension(".lvl");
	if (files.empty()) GTEST_SKIP() << "No client scene files under " << ClientsDir();

	for (const auto& path : files) {
		std::istringstream stream(Contents(path));
		LevelFile level;
		bool threw = false;
		try { level.Read(stream); } catch (const std::runtime_error&) { threw = true; }
		EXPECT_TRUE(!threw || IsDamaged(path)) << path;
	}
}

// The checks a set of edited zone files goes through (ZonePublish) must take the files the game itself ships:
// nothing the clients have reads as damaged, apart from the files that are
TEST_F(ClientZoneFilesTests, PublishChecksTakeEveryClientFile) {
	// The pre-launch builds (the 0.179 client and the alpha leaks) have test maps with commands and events from before
	// launch that the server doesn't know. A copy of one of their files in another folder is the same pre-launch file,
	// whichever copy the walk finds first
	const auto isPreLaunch = [](const std::filesystem::path& path) {
		const auto text = path.generic_string();
		return text.find("/0.179.12/") != std::string::npos || text.find("/leaks/") != std::string::npos;
	};
	const auto key = [](const std::filesystem::path& path) {
		std::error_code error;
		auto name = path.filename().string();
		std::ranges::transform(name, name.begin(), ::tolower);
		return std::tuple<std::string, uintmax_t>{ name, std::filesystem::file_size(path, error) };
	};
	std::set<std::tuple<std::string, uintmax_t>> seen, preLaunchFiles;
	for (const auto* extension : { ".luz", ".lvl", ".raw", ".lutriggers" }) {
		for (const auto& path : FilesWithExtension(extension)) if (isPreLaunch(path)) preLaunchFiles.insert(key(path));
	}
	// A .raw is only checked as terrain when a zone names it as its terrain: some clients ship other files with the
	// same extension (audio data next to a zone's terrain)
	std::set<std::tuple<std::string, uintmax_t>> terrainFiles;
	for (const auto& path : FilesWithExtension(".luz")) {
		std::istringstream stream(Contents(path));
		ZoneFile zone;
		try { zone.ReadHeader(stream); } catch (const std::runtime_error&) { continue; }
		if (zone.zoneRawPath.empty()) continue;
		if (const auto rawPath = FindFile(path.parent_path(), zone.zoneRawPath)) terrainFiles.insert(key(*rawPath));
	}
	size_t checked = 0;
	for (const auto* extension : { ".luz", ".lvl", ".raw", ".lutriggers" }) {
		for (const auto& path : FilesWithExtension(extension)) {
			const auto fileKey = key(path);
			const auto& name = std::get<0>(fileKey);
			if (name.ends_with(".raw") && !terrainFiles.contains(fileKey)) continue;
			if (!seen.insert(fileKey).second || IsDamaged(path)) continue;
			checked++;
			uint32_t version = 0;
			for (const auto& problem : ZonePublish::CheckContents(name, Contents(path), &version)) {
				// What must never happen is a file the game ships reading as damaged. Triggers and object settings
				// the server doesn't know are in shipped files (a misspelt command in one live zone, more in test
				// maps), and so are test maps' zone files from before launch with bytes after their last part.
				// Retail files must pass the trigger checks as they are; pre-launch ones (above) needn't.
				if (problem.code.starts_with("unknown_trigger") && preLaunchFiles.contains(fileKey)) continue;
				if (problem.code != "parse_failed" && !problem.code.starts_with("unknown_trigger")) continue;
				if (name.ends_with(".luz") && version < static_cast<uint32_t>(ZoneFile::FileFormatVersion::Launch)) continue;
				ADD_FAILURE() << path << ": " << problem.code << ": " << problem.message << (problem.offset ? " at " + std::to_string(*problem.offset) : "");
			}
		}
	}
	if (checked == 0) GTEST_SKIP() << "No client zone files under " << ClientsDir();
}

// The Headspace maps, in the first client on disk that has them: each zone reads with its property path "homespace"
// (a generated rectangle, price 1 for 29999, with a display name), its scene has the zone's spawn point (old maps keep it in the level's lighting) and a spawner of the property
// plaque (3315) for the property "homespace", near the spawn
TEST_F(ClientZoneFilesTests, HeadspaceMapsHaveASpawnAndAPlaque) {
	const std::map<uint32_t, std::string> headspaces = {
		{ 334, "test/head spcae/01/headspace_01.luz" }, { 358, "test/head space/03/headspace_03.luz" },
		{ 359, "test/head space/04/headspace_04.luz" }, { 345, "test/head space/05/headspace_05.luz" },
		{ 361, "test/head space/06/headspace_06.luz" }, { 362, "test/head space/07/headspace_07.luz" },
		{ 363, "test/head space/08/headspace_08.luz" }, { 364, "test/head space/09/headspace_09.luz" },
		{ 365, "test/head space/10/headspace_10.luz" },
	};
	std::filesystem::path maps;
	std::error_code error;
	for (const auto& client : std::filesystem::directory_iterator(ClientsDir(), error)) {
		if (std::filesystem::is_regular_file(client.path() / "res" / "maps" / headspaces.begin()->second, error)) {
			maps = client.path() / "res" / "maps";
			break;
		}
	}
	if (maps.empty()) GTEST_SKIP() << "No client with the Headspace maps under " << ClientsDir();

	for (const auto& [mapId, luz] : headspaces) {
		SCOPED_TRACE(luz);
		std::istringstream stream(Contents(maps / luz));
		ZoneFile zone;
		zone.Read(stream);
		ASSERT_FALSE(stream.fail());
		EXPECT_EQ(zone.worldID, mapId);
		// luz v36: no spawn point of its own
		EXPECT_EQ(zone.fileFormatVersion, ZoneFile::FileFormatVersion::Alpha);

		const auto path = std::ranges::find_if(zone.paths, [](const Path& p) { return p.pathName == "homespace"; });
		ASSERT_NE(path, zone.paths.end());
		EXPECT_EQ(path->pathType, PathType::Property);
		EXPECT_EQ(path->property.pathType, PropertyPathType::GenetatedRectangle);
		// what a Headspace's claim and picker take from it: price 1 for 29999, and a display name
		EXPECT_EQ(path->property.price, 1);
		EXPECT_EQ(path->property.rentalTime, 29999u);
		EXPECT_FALSE(path->property.displayName.empty());

		ASSERT_EQ(zone.scenes.size(), 1u);
		const auto lvl = FindFile((maps / luz).parent_path(), zone.scenes[0].filename);
		ASSERT_TRUE(lvl.has_value());
		std::istringstream levelStream(Contents(*lvl));
		LevelFile level;
		level.Read(levelStream);
		EXPECT_EQ(level.version, 39u);
		ASSERT_TRUE(level.lighting.hasSpawnPoint);
		EXPECT_NE(level.lighting.spawnPosition, NiPoint3Constant::ZERO);

		const auto plaque = std::ranges::find_if(level.objects, [](const SceneObject& object) {
			const auto spawns = object.settings.find(u"spawntemplate");
			return spawns != object.settings.end() && spawns->second->GetValueAsString() == "3315";
		});
		ASSERT_NE(plaque, level.objects.end());
		EXPECT_EQ(plaque->lot, 176); // a spawner
		const auto property = plaque->settings.find(u"propertyName");
		ASSERT_NE(property, plaque->settings.end());
		EXPECT_EQ(property->second->GetValueAsString(), "homespace");
		// the spawn is 13 to 28 units from the plaque on every map
		EXPECT_LT(NiPoint3::Distance(plaque->position, level.lighting.spawnPosition), 30.0f);
	}
}
