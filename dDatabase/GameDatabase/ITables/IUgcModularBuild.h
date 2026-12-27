#ifndef IUGCMODULARBUILD_H
#define IUGCMODULARBUILD_H

#include <cstdint>
#include <optional>
#include <string>

class IUgcModularBuild {
public:
	struct Build {
		LWOOBJID id{};
		std::string modules; // Such as "1:4713+1:4714+1:4715"
		LWOOBJID combinationId{}; // 0 when it isn't recorded yet
	};

	// Inserts a car or rocket build. combinationId is the combination of its modules (UgcModularKey::CombinationId).
	virtual void InsertUgcBuild(const std::string& modules, const LWOOBJID bigId, const std::optional<LWOOBJID> characterId, const LWOOBJID combinationId) = 0;
	virtual void DeleteUgcBuild(const LWOOBJID bigId) = 0;

	// Gets a car or rocket build.
	virtual std::optional<IUgcModularBuild::Build> GetUgcBuild(const LWOOBJID bigId) = 0;

	// Sets the combination of modules a build is made of.
	virtual void SetModularBuildCombination(const LWOOBJID bigId, const LWOOBJID combinationId) = 0;
};

#endif  //!IUGCMODULARBUILD_H
