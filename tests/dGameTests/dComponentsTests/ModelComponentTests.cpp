#include "GameDependencies.h"

#include "BitStream.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "GameMessages.h"
#include "ModelComponent.h"
#include "PropertyManagementComponent.h"

#include <gtest/gtest.h>

class ModelComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
	}

	void TearDown() override {
		TearDownDependencies();
	}

	// The bits a model's serialization writes
	static uint32_t SerializedBits(Entity& entity) {
		auto* model = entity.AddComponent<ModelComponent>(-1);
		RakNet::BitStream bitStream;
		model->Serialize(bitStream, true);
		return bitStream.GetNumberOfBitsUsed();
	}
};

// Model block (1 + 1 + 32 + 96 + 128); the item block in front of it is the ItemComponent's
constexpr uint32_t ModelBlockBits = 258;
// Behavior info: flag, count, paused, and on the initial update the editing info flag
constexpr uint32_t BehaviorBits = 1 + 32 + 1 + 1;

// The client reads the behaviors only for property and inventory models (ObjectLoader2::LoadModelBehaviorsComponent)
TEST_F(ModelComponentTests, OtherModelsHaveNoBehaviorInfo) {
	Entity entity(1, info);
	EXPECT_EQ(SerializedBits(entity), ModelBlockBits);
}

TEST_F(ModelComponentTests, PropertyModelsHaveBehaviorInfo) {
	EntityInfo propertyInfo = info;
	propertyInfo.settings.Insert<bool>(u"propertyObjectID", true);
	Entity entity(1, propertyInfo);
	EXPECT_EQ(SerializedBits(entity), ModelBlockBits + BehaviorBits);
}

TEST_F(ModelComponentTests, InventoryModelsHaveBehaviorInfo) {
	EntityInfo inventoryInfo = info;
	inventoryInfo.settings.Insert<bool>(u"inInventory", true);
	Entity entity(1, inventoryInfo);
	EXPECT_EQ(SerializedBits(entity), ModelBlockBits + BehaviorBits);
}

// A placed model never given a type in the behavior editor: live sent modelType -1 on premade models (98 of 98) and
// standard (2) on brick built ones (LOT 14); the model block carries the same value
TEST_F(ModelComponentTests, PlacedModelTypeAsLive) {
	for (const auto& [lot, modelType] : std::vector<std::pair<LOT, int32_t>>{ { 14, 2 }, { 12504, -1 } }) {
		LwoNameValue config;
		PropertyManagementComponent::InsertModelConfig(config, lot, 1152921510000400001);
		ASSERT_NE(config.find(u"modelType"), config.end());
		EXPECT_EQ(config.find(u"modelType")->second->GetValueAsString(), std::to_string(modelType));
		EXPECT_EQ(config.find(u"userModelID")->second->GetValueAsString(), "1152921510000400001");
		EXPECT_NE(config.find(u"propertyObjectID"), config.end());
		EXPECT_NE(config.find(u"componentWhitelist"), config.end());

		EntityInfo placedInfo = info;
		placedInfo.settings = config;
		Entity entity(1, placedInfo);
		auto* model = entity.AddComponent<ModelComponent>(-1);
		RakNet::BitStream bitStream;
		model->Serialize(bitStream, true);
		bitStream.IgnoreBits(2);
		int32_t written{};
		ASSERT_TRUE(bitStream.Read(written));
		EXPECT_EQ(written, modelType);
	}
}
