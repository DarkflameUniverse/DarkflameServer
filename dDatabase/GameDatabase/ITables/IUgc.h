#ifndef __IUGC__H__
#define __IUGC__H__

#include <cstdint>
#include <sstream>
#include <optional>
#include <string>
#include <string_view>

class IUgc {
public:
	struct Model {
		std::stringstream lxfmlData;
		LWOOBJID id{};
		LWOOBJID modelID{};
	};

	// Whose files a ugc_file_checksums row is of
	enum class eFileOwner : int32_t {
		MODEL = 0, // A player model, stored under its ugc id
		COMBINATION = 1 // A combination of car or rocket modules, stored under its combination id
	};

	// The MD5 and size of a UGC file as the client has it once downloaded and inflated, and where it is stored
	struct FileChecksum {
		std::string md5; // 32 lowercase hex digits
		uint32_t size{};
		eFileOwner owner{};
		LWOOBJID storageId{};
	};

	// Gets all UGC models for the given property id.
	virtual std::vector<IUgc::Model> GetUgcModels(const LWOOBJID& propertyId) = 0;

	// Gets all Ugcs models.
	virtual std::vector<IUgc::Model> GetAllUgcModels() = 0;
	
	// Removes ugc models that are not referenced by any property.
	virtual void RemoveUnreferencedUgcModels() = 0;

	// Deletes the ugc model for the given model id.
	virtual void DeleteUgcModelData(const LWOOBJID& modelId) = 0;

	// Inserts a new UGC model into the database.
	virtual void UpdateUgcModelData(const LWOOBJID& modelId, std::stringstream& lxfml) = 0;

	virtual std::optional<IUgc::Model> GetUgcModel(const LWOOBJID ugcId) = 0;

	// Gets the checksum of a blueprint's file (such as icon.dds), looking it up as a player model first and then as a car or rocket build through its combination of modules.
	virtual std::optional<IUgc::FileChecksum> GetUgcFileChecksum(const LWOOBJID blueprintId, const std::string_view file) = 0;

	// Records the checksum of a file made for a model or a combination of modules.
	virtual void SetUgcFileChecksum(const IUgc::eFileOwner owner, const LWOOBJID storageId, const std::string_view file, const std::string_view md5, const uint32_t size) = 0;
};
#endif  //!__IUGC__H__
