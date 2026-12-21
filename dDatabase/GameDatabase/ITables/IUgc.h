#ifndef __IUGC__H__
#define __IUGC__H__

#include <cstdint>
#include <sstream>
#include <optional>
#include <string>
#include <string_view>

class IUgc {
public:
	// Shared by the MySQL and SQLite backends (and their tests)
	// An unsplit save is kept while any model split from it is
	static constexpr const char* REMOVE_UNREFERENCED_UNSPLIT_SQL =
		"DELETE FROM ugc_unsplit WHERE id NOT IN (SELECT unsplit_id FROM ugc WHERE unsplit_id IS NOT NULL);";
	// Run before a model is deleted, with the model's id twice: removes the save it was split from if no other model
	// was split from it
	static constexpr const char* DELETE_MODEL_UNSPLIT_SQL =
		"DELETE FROM ugc_unsplit WHERE id = (SELECT unsplit_id FROM ugc WHERE id = ?) "
		"AND NOT EXISTS (SELECT 1 FROM ugc WHERE ugc.unsplit_id = ugc_unsplit.id AND ugc.id <> ?);";

	struct Model {
		std::stringstream lxfmlData;
		LWOOBJID id{};
		LWOOBJID modelID{};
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
};
#endif  //!__IUGC__H__
