#include "NpDirtDropObject.h"

#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "InventoryComponent.h"
#include "Inventory.h"
#include "Item.h"
#include "MovementAIComponent.h"
#include "ProximityMonitorComponent.h"
#include "RenderComponent.h"

namespace {
	constexpr float DEFAULT_PROX = 8.0f;
	constexpr float COOLDOWN = 5.0f;
	constexpr float STOP_DURATION = 4.0f;
	constexpr float BRICK_DROP_DURATION = 1.0f;
	const std::u16string USABLE = u"Usable";
}

void NpDirtDropObject::OnStartup(Entity* self) {
	self->SetVar<bool>(USABLE, true);
	// SetProximityRadius { radius } with no name
	self->SetProximityRadius(DEFAULT_PROX, "");
}

void NpDirtDropObject::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpDirtDropObject::OnFireEventServerSide>();
	registrar.Register<&NpDirtDropObject::OnTimerDone>();
}

void NpDirtDropObject::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	if (event.msg.args != u"dirtDrop") return;
	if (!self->GetVar<bool>(USABLE)) return;
	self->SetVar<bool>(USABLE, false);
	self->AddTimer("Cooldown", COOLDOWN);

	if (event.sender) GameMessages::PlayFXEffect(event.sender->GetObjectID(), -1, u"press", "").Send(UNASSIGNED_SYSTEM_ADDRESS);

	const auto* const destroyable = self->GetComponent<DestroyableComponent>();
	if (destroyable && destroyable->GetIsSmashable()) self->Smash();

	self->AddTimer("StopTargets", BRICK_DROP_DURATION);
}

void NpDirtDropObject::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	if (msg.name == "Cooldown") {
		self->SetVar<bool>(USABLE, true);
		return;
	}
	if (msg.name != "StopTargets") return;

	const auto* const proximity = self->GetComponent<ProximityMonitorComponent>();
	if (!proximity) return;
	// Copied: what follows can change who is in range
	const auto objects = proximity->GetProximityObjects("");
	for (const auto id : objects) {
		auto* const target = Game::entityManager->GetEntity(id);
		if (!target) continue;
		target->CancelAllTimers();
		GameMessages::StopMoving stop;
		stop.target = id;
		target->HandleMsg(stop);
		// GetInventoryItemInSlot then UnEquipInventory
		auto* const inventory = target->GetComponent<InventoryComponent>();
		auto* const items = inventory ? inventory->GetInventory(eInventoryType::ITEMS) : nullptr;
		auto* const item = items ? items->FindItemBySlot(0) : nullptr;
		if (item) inventory->UnEquipItem(item);
		RenderComponent::PlayAnimation(target, u"dirtDrop");
		target->AddTimer("Continue", STOP_DURATION);
	}
}
