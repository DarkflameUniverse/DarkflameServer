#pragma once

#include <functional>
#include <string>
#include <vector>

#include "dCommonVars.h"

namespace tinyxml2 {
	class XMLDocument;
};

/**
 * Cars and rockets built before builds were recorded were saved with no subkey, so they have no ugc_modular_build row
 * and the client has no blueprint id to ask for their icon with. This gives each one what a new build gets in
 * ModularBuildFinish: a persistent id as its subkey and a ugc_modular_build row with its modules and owner.
 * Only modular builds have assemblyPartLOTs (saved as x@ma).
 */
namespace ModularBuildIdMigration {
	struct NewBuild {
		LWOOBJID id{};
		std::string modules; // As ugc_modular_build.ldf_config, such as "1:8129+1:8130+1:8131"
	};

	/**
	 * Gives every item in a character's saved xml that has modules and no subkey the next id as its subkey
	 * @param document The character's xml, changed in place
	 * @param nextId Returns the id to give the next build
	 * @return The builds to insert into ugc_modular_build
	 */
	std::vector<NewBuild> AssignIds(tinyxml2::XMLDocument& document, const std::function<LWOOBJID()>& nextId);

	void Run();
};
