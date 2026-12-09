#include "ShootingGalleryZone.h"

#include "ShootingGalleryCannon.h"

#include "CombatMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "eStateChangeType.h"

void ShootingGalleryZone::OnStartup(Entity* self) {
	// SetVar("CONSTANTS") and SetVar("timelimit"): the cannon takes the same constants (GetConstants)
}

Entity* ShootingGalleryZone::GetCannon(Entity* self) {
	return Game::entityManager->GetEntity(GetState(self).cannonObject);
}

ShootingGalleryCannon* ShootingGalleryZone::GetCannonScript(Entity* self) {
	auto* const cannon = GetCannon(self);
	return cannon != nullptr ? dynamic_cast<ShootingGalleryCannon*>(cannon->GetScript()) : nullptr;
}

// --------------------------------------------------------------
// enterCannon: put the player in the cannon, does not start the cannon
// --------------------------------------------------------------
void ShootingGalleryZone::EnterCannon(Entity* self) {
	auto& state = GetState(self);
	if (state.bLoaded) return;

	// get the cannon and the player
	auto* const cannon = GetCannon(self);
	auto* const player = Game::entityManager->GetEntity(state.activityPlayer);

	if (cannon == nullptr || player == nullptr) return;

	// if we have both start it
	FreezePlayer(player, true);
	state.bLoaded = true;
	if (auto* const cannonScript = GetCannonScript(self)) cannonScript->RequestActivityEnter(cannon, player);
}

// freezePlayer
void ShootingGalleryZone::FreezePlayer(Entity* player, const bool bFreeze) {
	GameMessages::SetStunned stun;
	stun.target = player->GetObjectID();
	stun.StateChangeType = bFreeze ? eStateChangeType::PUSH : eStateChangeType::POP;
	stun.bCantMove = true;
	stun.bCantAttack = true;
	stun.bCantInteract = true;
	stun.Send(player->GetSystemAddress());
}

// --------------------------------------------------------------
// mainPlayerLoaded: called when Player Loads into Zone
// --------------------------------------------------------------
void ShootingGalleryZone::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	// onObjectLoaded: ObjectLoaded is a message objects send the zone control
	registrar.Register<&ShootingGalleryZone::OnObjectLoaded>();
	registrar.Register<&ShootingGalleryZone::OnPlayerLoaded>();
	registrar.Register<&ShootingGalleryZone::OnActivityStateChangeRequest>();
	registrar.Register<&ShootingGalleryZone::OnMessageBoxResponse>();
}

void ShootingGalleryZone::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	// CancelMission{missionID = 30}: there is no mission 30
	GetState(self).activityPlayer = player->GetObjectID();
}

// onObjectLoaded, then the cannon's notifyObjectLoaded
bool ShootingGalleryZone::OnObjectLoaded(Entity* self, GameMessages::ObjectLoaded& objectLoaded) {
	MainObjectLoaded(self, objectLoaded.objectID, objectLoaded.lot);
	auto* const cannon = GetCannon(self);
	if (auto* const cannonScript = GetCannonScript(self)) cannonScript->NotifyObjectLoaded(cannon, objectLoaded.objectID, objectLoaded.lot);
	return true;
}

void ShootingGalleryZone::MainObjectLoaded(Entity* self, const LWOOBJID objectID, const LOT templateID) {
	// Cannon Object Loaded
	if (templateID == GetConstants().CANNON_TEMPLATEID) {
		// store the cannon object for use later
		GetState(self).cannonObject = objectID;
		// try to put the player in the cannon
		EnterCannon(self);
	}
}

// onActivityStateChangeRequest, then the cannon's notifyActivityStateChangeRequest
void ShootingGalleryZone::OnActivityStateChangeRequest(Entity* self, GameMessages::ActivityStateChangeRequestEvent& event) {
	[[maybe_unused]] const LWOOBJID senderID = event.msg.objectID;
	[[maybe_unused]] const int32_t value1 = event.msg.value1;
	[[maybe_unused]] const int32_t value2 = event.msg.value2;
	[[maybe_unused]] const std::u16string& stringValue = event.msg.stringValue;
	if (stringValue == u"clientready") {
		// put the player in the cannon
		EnterCannon(self);
	}
	auto* const cannon = GetCannon(self);
	if (auto* const cannonScript = GetCannonScript(self)) cannonScript->NotifyActivityStateChangeRequest(cannon, value1);
}

// The cannon's notifyMessageBoxRespond
void ShootingGalleryZone::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	auto* const cannon = GetCannon(self);
	if (auto* const cannonScript = GetCannonScript(self)) cannonScript->NotifyMessageBoxRespond(cannon, sender, button, identifier);
}
