// An object walks its components in the order they were made (the client's component list), not by type:
// each frame's Run, a player coming into or out of scope, a character's save, Shutdown and deletion.

#include "GameDependencies.h"

#include "Component.h"
#include "Entity.h"
#include "eReplicaComponentType.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {
	std::vector<std::string> g_Calls;

	// A component that writes down what the object asked of it
	template <eReplicaComponentType Type, char Name>
	class OrderProbe final : public Component {
	public:
		static constexpr eReplicaComponentType ComponentType = Type;
		OrderProbe(Entity* parent, const int32_t id) : Component(parent, id) {}
		~OrderProbe() override { Note("delete"); }
		void Startup() override { Note("startup"); }
		void Run(float) override { Note("run"); }
		void OnEnterScope(Entity&) override { Note("enter"); }
		void OnLeaveScope(Entity&) override { Note("leave"); }
		void WriteSaveData(tinyxml2::XMLDocument&) override { Note("save"); }
		void Preshutdown() override { Note("preshutdown"); }
		void Shutdown() override { Note("shutdown"); }
	private:
		static void Note(const char* const what) { g_Calls.push_back(std::string{ what } + " " + Name); }
	};

	// Made in the order C, A, B: neither the order of their types nor of their names
	using ProbeC = OrderProbe<eReplicaComponentType::CHEST, 'C'>;         // 21
	using ProbeA = OrderProbe<eReplicaComponentType::ICON_ONLY, 'A'>;     // 15
	using ProbeB = OrderProbe<eReplicaComponentType::BOUNCER, 'B'>;       // 6

	// What a component deleted after C and A still finds on its object
	struct Seen { bool c = true; bool a = true; };
	Seen g_Seen;

	class Watcher final : public Component {
	public:
		static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::DROP_EFFECT;
		Watcher(Entity* parent, const int32_t id) : Component(parent, id) {}
		~Watcher() override {
			g_Seen.c = GetParent()->GetComponent<ProbeC>() != nullptr;
			g_Seen.a = GetParent()->GetComponent<ProbeA>() != nullptr;
		}
	};

	std::vector<std::string> Calls(const std::string& what) {
		return { what + " C", what + " A", what + " B" };
	}
}

class ComponentListOrderTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		g_Calls.clear();
		entity = std::make_unique<Entity>(15, info);
		entity->AddComponent<ProbeC>(0);
		entity->AddComponent<ProbeA>(0);
		entity->AddComponent<ProbeB>(0);
		g_Calls.clear();
	}
	void TearDown() override {
		entity.reset();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> entity;
};

TEST_F(ComponentListOrderTests, EachFrameRunsTheComponentsInTheOrderTheyWereMade) {
	entity->Update(0.0f);
	EXPECT_EQ(g_Calls, Calls("run"));
}

TEST_F(ComponentListOrderTests, ScopeChangesReachTheComponentsInTheOrderTheyWereMade) {
	Entity player(16, info);
	entity->OnEnterScope(player);
	EXPECT_EQ(g_Calls, Calls("enter"));
	g_Calls.clear();
	entity->OnLeaveScope(player);
	EXPECT_EQ(g_Calls, Calls("leave"));
}

TEST_F(ComponentListOrderTests, TheSaveWalksTheComponentsInTheOrderTheyWereMade) {
	tinyxml2::XMLDocument doc;
	entity->UpdateXMLDoc(doc);
	EXPECT_EQ(g_Calls, Calls("save"));
}

TEST_F(ComponentListOrderTests, TheComponentsShutDownThenAreDeletedInTheOrderTheyWereMade) {
	entity.reset();
	auto expected = Calls("preshutdown");
	for (const auto& call : Calls("shutdown")) expected.push_back(call);
	for (const auto& call : Calls("delete")) expected.push_back(call);
	EXPECT_EQ(g_Calls, expected);
}

TEST_F(ComponentListOrderTests, ADeletedComponentIsGoneForTheOnesDeletedAfterIt) {
	// The watcher is deleted last; by then C and A read as absent
	g_Seen = {};
	entity->AddComponent<Watcher>(0);
	entity.reset();
	EXPECT_FALSE(g_Seen.c);
	EXPECT_FALSE(g_Seen.a);
}

TEST_F(ComponentListOrderTests, AComponentMadeAfterLoadingRunsAfterTheOthers) {
	using ProbeD = OrderProbe<eReplicaComponentType::INVALID, 'D'>;
	entity->AddComponent<ProbeD>(0);
	g_Calls.clear();
	entity->Update(0.0f);
	auto expected = Calls("run");
	expected.push_back("run D");
	EXPECT_EQ(g_Calls, expected);
}
