#include "MonCoreSmashableDoors.h"
#include "EntityManager.h"

void MonCoreSmashableDoors::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&MonCoreSmashableDoors::OnDie>();
}

void MonCoreSmashableDoors::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	auto myNum = self->GetVarAsString(u"spawner_name");

	myNum = myNum.substr(myNum.length() - 1, 1);

	auto triggerGroup = "CoreNookTrig0" + myNum;

	// Get the trigger
	auto triggers = Game::entityManager->GetEntitiesInGroup(triggerGroup);

	if (triggers.empty()) {
		return;
	}

	for (auto trigger : triggers) {
		trigger->OnFireEventServerSide(self, "DoorSmashed");
	}
}
