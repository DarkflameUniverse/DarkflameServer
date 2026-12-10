#include "NjGarmadonCelebration.h"
#include "FlagComponent.h"
#include "Character.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ePlayerFlag.h"

void NjGarmadonCelebration::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjGarmadonCelebration::OnCollisionPhantom>();
}

void NjGarmadonCelebration::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	auto* const flagComponent = target->GetComponent<FlagComponent>();

	if (flagComponent == nullptr) {
		return;
	}

	if (!flagComponent->GetFlag(ePlayerFlag::NJ_GARMADON_CINEMATIC_SEEN)) {
		flagComponent->SetFlag(ePlayerFlag::NJ_GARMADON_CINEMATIC_SEEN, true);

		GameMessages::StartCelebrationEffect celebration;
		celebration.target = target->GetObjectID();
		celebration.celebrationID = GarmadonCelebrationID;
		celebration.SendToClient(target->GetSystemAddress());
	}
}
