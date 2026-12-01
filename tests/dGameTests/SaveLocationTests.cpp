#include "GameDependencies.h"

#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "Character.h"
#include "dConfig.h"
#include "dZoneManager.h"

#include <gtest/gtest.h>

// Where a character logs back in: a world saves it, an activity's own instance (a clone, as the Fire Temple)
// never does, and a property (also a clone) does only with save_property_location
class SaveLocationTests : public GameDependenciesTest {
protected:
	static constexpr LWOMAPID PropertyMap = 1150;

	void SetUp() override {
		SetUpDependencies();
		CDPropertyTemplate property{};
		property.id = 1;
		property.mapID = PropertyMap;
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().push_back(property);
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
		TearDownDependencies();
	}

	static void SavePropertyLocation(const bool on) {
		Game::config->SetDatabaseValues({ { "save_property_location", on ? "1" : "0" } }, {});
	}
};

TEST_F(SaveLocationTests, AWorldSavesTheLocation) {
	Game::zoneManager->LoadZone(LWOZONEID(2000, 4, 0));
	EXPECT_TRUE(Character::SavesLocationInThisZone());
}

TEST_F(SaveLocationTests, AnActivityInstanceNeverSavesIt) {
	Game::zoneManager->LoadZone(LWOZONEID(2100, 6, 1065234592));
	SavePropertyLocation(false);
	EXPECT_FALSE(Character::SavesLocationInThisZone());
	SavePropertyLocation(true);
	EXPECT_FALSE(Character::SavesLocationInThisZone());
}

TEST_F(SaveLocationTests, APropertySavesItOnlyWhenAsked) {
	Game::zoneManager->LoadZone(LWOZONEID(PropertyMap, 1, 77));
	SavePropertyLocation(false);
	EXPECT_FALSE(Character::SavesLocationInThisZone());
	SavePropertyLocation(true);
	EXPECT_TRUE(Character::SavesLocationInThisZone());
}
