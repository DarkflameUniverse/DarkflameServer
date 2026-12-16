#include "GameDependencies.h"

#include "BitStream.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Entity.h"
#include "GameMessages.h"
#include "ModelComponent.h"
#include "PropertyManagementComponent.h"
#include "SimplePhysicsComponent.h"
#include "ControllablePhysicsComponent.h"
#include "PathfindingComponent.h"
#include "PhysicsSystemComponent.h"
#include "eReplicaComponentType.h"
#include "CDObjectsTable.h"
#include "CDClientDatabase.h"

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

// Live sent modelBehaviors (the behavior count, u32) only on models with behaviors, premade and brick built alike
TEST_F(ModelComponentTests, ModelBehaviorsIsTheBehaviorCount) {
	for (const LOT lot : { 14, 12504 }) {
		LwoNameValue none;
		none.Insert<std::string>(u"userModelBehaviors", "0,0,0,0,0");
		PropertyManagementComponent::InsertModelConfig(none, lot, 1);
		EXPECT_EQ(none.find(u"modelBehaviors"), none.end()) << lot;

		LwoNameValue unset;
		PropertyManagementComponent::InsertModelConfig(unset, lot, 1);
		EXPECT_EQ(unset.find(u"modelBehaviors"), unset.end()) << lot;

		LwoNameValue two;
		two.Insert<std::string>(u"userModelBehaviors", "10447,0,10448,0,0");
		PropertyManagementComponent::InsertModelConfig(two, lot, 1);
		ASSERT_NE(two.find(u"modelBehaviors"), two.end()) << lot;
		EXPECT_EQ(two.find(u"modelBehaviors")->second->GetValueType(), LDF_TYPE_U32);
		EXPECT_EQ(two.find(u"modelBehaviors")->second->GetValueAsString(), "2");
	}
	EXPECT_EQ(PropertyManagementComponent::BehaviorCount(""), 0u);
	EXPECT_EQ(PropertyManagementComponent::BehaviorCount("0,0,0,0,0"), 0u);
	EXPECT_EQ(PropertyManagementComponent::BehaviorCount("5,6,7,8,9"), 5u);
}

// The client (ObjectLoader2::CreateModelComponent) gives a model without modelBehaviors its registry's physics, or
// simple keyframed physics; with modelBehaviors simple dynamic physics (controllable and pathfinding for a ground
// model, type 0), the registry's physics id kept. DLU's components and motion state follow the same config
TEST_F(ModelComponentTests, PhysicsFollowsModelBehaviors) {
	constexpr LOT PREMADE = 7001;
	// Loading the object looks up its destroyable's faction
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	const auto add = [&registry](const LOT lot, const eReplicaComponentType type, const uint32_t id) {
		registry.insert_or_assign(static_cast<uint64_t>(type) << 32 | static_cast<uint64_t>(lot), id);
		registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
	};
	add(PREMADE, eReplicaComponentType::SIMPLE_PHYSICS, 3001);
	add(PREMADE, eReplicaComponentType::MODEL, 1);
	add(14, eReplicaComponentType::MODEL, 1);
	for (const LOT lot : { PREMADE, 14 }) {
		CDObjects object{};
		object.id = lot;
		CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(lot, object);
	}

	struct Case { LOT lot; std::string behaviors; std::optional<int32_t> modelType; bool controllable; int32_t physicsId; uint32_t motion; };
	const std::vector<Case> cases{
		{ PREMADE, "0,0,0,0,0", std::nullopt, false, 3001, SimplePhysicsComponent::MOTION_TYPE_KEYFRAMED },
		{ PREMADE, "5,0,0,0,0", std::nullopt, false, 3001, SimplePhysicsComponent::MOTION_TYPE_DYNAMIC },
		{ PREMADE, "5,0,0,0,0", 0, true, 3001, 0 },
		{ 14, "0,0,0,0,0", std::nullopt, false, 4247, SimplePhysicsComponent::MOTION_TYPE_KEYFRAMED },
		{ 14, "5,0,0,0,0", std::nullopt, false, 4247, SimplePhysicsComponent::MOTION_TYPE_DYNAMIC },
		{ 14, "5,0,0,0,0", 0, true, 4246, 0 },
	};
	LWOOBJID id = 288300744895990100;
	for (const auto& test : cases) {
		EntityInfo modelInfo = info;
		modelInfo.lot = test.lot;
		modelInfo.settings.Insert<std::string>(u"userModelBehaviors", test.behaviors);
		PropertyManagementComponent::InsertModelConfig(modelInfo.settings, test.lot, 1);
		if (test.modelType) modelInfo.settings.Insert<int32_t>(u"modelType", *test.modelType);
		Entity model(id++, modelInfo);
		model.Initialize();
		const auto label = std::to_string(test.lot) + " " + test.behaviors + " " + std::to_string(test.modelType.value_or(-2));
		ASSERT_TRUE(model.GetComponent<ModelComponent>()) << label;
		if (test.controllable) {
			auto* const physics = model.GetComponent<ControllablePhysicsComponent>();
			ASSERT_TRUE(physics) << label;
			EXPECT_EQ(physics->GetComponentID(), test.physicsId) << label;
			EXPECT_FALSE(model.GetComponent<SimplePhysicsComponent>()) << label;
			EXPECT_TRUE(model.GetComponent<PathfindingComponent>()) << label;
		} else {
			auto* const physics = model.GetComponent<SimplePhysicsComponent>();
			ASSERT_TRUE(physics) << label;
			EXPECT_EQ(physics->GetComponentID(), test.physicsId) << label;
			EXPECT_EQ(physics->GetPhysicsMotionState(), test.motion) << label;
			EXPECT_FALSE(model.GetComponent<ControllablePhysicsComponent>()) << label;
		}
	}
}

// LWOPhysicsSystemComponent::Allocator: a "LUP created object" (registry model + physics system, e.g. LOT 7138) gets
// its physics system from the registry; with model behaviors the id is left to the model case (simple physics with it)
TEST_F(ModelComponentTests, PhysicsSystemIsLeftToTheModelCase) {
	constexpr LOT LUP_OBJECT = 7138;
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Factions (faction INTEGER, enemyList TEXT);");
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::PHYSICS_SYSTEM) << 32 | LUP_OBJECT, 2009);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::MODEL) << 32 | LUP_OBJECT, 1);
	registry.insert_or_assign(static_cast<uint64_t>(LUP_OBJECT), 0);
	CDObjects object{};
	object.id = LUP_OBJECT;
	CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(LUP_OBJECT, object);

	LWOOBJID id = 288300744895990200;
	for (const bool behaviors : { false, true }) {
		EntityInfo modelInfo = info;
		modelInfo.lot = LUP_OBJECT;
		// Not a property model (its component whitelist would drop the physics system): a level object, or one
		// with model behaviors (modelType + modelBehaviors in its config)
		if (behaviors) {
			modelInfo.settings.Insert<std::string>(u"userModelBehaviors", "5,0,0,0,0");
			modelInfo.settings.Insert<int32_t>(u"modelType", 1);
			modelInfo.settings.Insert<uint32_t>(u"modelBehaviors", 1);
		}
		Entity model(id++, modelInfo);
		model.Initialize();
		ASSERT_TRUE(model.GetComponent<ModelComponent>()) << behaviors;
		if (behaviors) {
			EXPECT_FALSE(model.GetComponent<PhysicsSystemComponent>());
			auto* const physics = model.GetComponent<SimplePhysicsComponent>();
			ASSERT_TRUE(physics);
			EXPECT_EQ(physics->GetComponentID(), 2009);
		} else {
			auto* const physics = model.GetComponent<PhysicsSystemComponent>();
			ASSERT_TRUE(physics);
			EXPECT_EQ(physics->GetComponentID(), 2009);
			EXPECT_FALSE(model.GetComponent<SimplePhysicsComponent>());
		}
	}
}

// A model type the behavior editor gave the model (saved in properties_contents.model_type) wins over the default
TEST_F(ModelComponentTests, SavedModelTypeIsSent) {
	for (const LOT lot : { 14, 12504 }) {
		for (const int32_t saved : { -1, 0, 1, 2 }) {
			LwoNameValue config;
			PropertyManagementComponent::InsertModelConfig(config, lot, 1, saved);
			EXPECT_EQ(config.find(u"modelType")->second->GetValueAsString(), std::to_string(saved)) << lot;
		}
	}
}

// Placing a model item: its userModelPhysicsType becomes the placed model's modelType, -1 read as standard (2); an
// item without one leaves the default
TEST_F(ModelComponentTests, TheItemsModelTypeIsPlaced) {
	for (const auto& [kept, placed] : std::vector<std::pair<int32_t, int32_t>>{ { -1, 2 }, { 0, 0 }, { 1, 1 }, { 2, 2 } }) {
		LwoNameValue item;
		item.Insert<int32_t>(u"userModelPhysicsType", kept);
		EXPECT_EQ(PropertyManagementComponent::PlacedModelType(item), placed) << kept;
	}
	EXPECT_FALSE(PropertyManagementComponent::PlacedModelType(LwoNameValue{}).has_value());
	// An item saved and loaded again (the character's `up` as text) reads the same
	LwoNameValue loaded;
	loaded.Insert<std::string>(u"userModelPhysicsType", "0");
	EXPECT_EQ(PropertyManagementComponent::PlacedModelType(loaded), 0);
}

// Picking a model up: its item keeps the model's type, the default when the behavior editor never gave it one
TEST_F(ModelComponentTests, APickedUpModelKeepsItsType) {
	for (const LOT lot : { 14, 12504 }) {
		info.lot = lot;
		Entity model(1, info);
		EXPECT_EQ(PropertyManagementComponent::ItemPhysicsType(model), PropertyManagementComponent::DefaultModelType(lot));
		model.SetVar<int32_t>(u"modelType", 0);
		EXPECT_EQ(PropertyManagementComponent::ItemPhysicsType(model), 0);
	}
}
