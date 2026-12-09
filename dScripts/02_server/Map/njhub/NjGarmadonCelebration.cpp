#include "NjGarmadonCelebration.h"
#include "Character.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ePlayerFlag.h"

void NjGarmadonCelebration::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjGarmadonCelebration::OnCollisionPhantom>();
}

void NjGarmadonCelebration::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	auto* character = target->GetCharacter();

	if (character == nullptr) {
		return;
	}

	if (!character->GetPlayerFlag(ePlayerFlag::NJ_GARMADON_CINEMATIC_SEEN)) {
		character->SetPlayerFlag(ePlayerFlag::NJ_GARMADON_CINEMATIC_SEEN, true);

		GameMessages::StartCelebrationEffect celebration;
		celebration.target = target->GetObjectID();
		celebration.celebrationID = GarmadonCelebrationID;
		celebration.SendToClient(target->GetSystemAddress());
	}
}
