#include "GpPiece.h"

#include "CombatMessages.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Logger.h"
#include "RenderComponent.h"

namespace {
	// GetLinearVelocity
	NiPoint3 LinearVelocity(const Entity& target) {
		const auto* const physics = target.GetComponent<ControllablePhysicsComponent>();
		return physics ? physics->GetVelocity() : NiPoint3Constant::ZERO;
	}

	void Knockback(const Entity& target, const NiPoint3& vector) {
		GameMessages::Knockback knockback;
		knockback.target = target.GetObjectID();
		knockback.vector = vector;
		knockback.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void GpPiece::OnStartup(Entity* self) {
	const auto controls = Game::entityManager->GetEntitiesInGroup(m_Group);
	auto* const control = controls.empty() ? nullptr : controls.front();
	if (m_TimerOnlyWithControl && !control) {
		LOG("Yegge rules");
		return;
	}
	self->AddTimer(m_Timer, 0.2f);
	self->SetVar<LWOOBJID>(CONTROL_OBJECT, control ? control->GetObjectID() : LWOOBJID_EMPTY);
}

void GpPiece::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpPiece::OnTimerDone>();
}

void GpPiece::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	if (msg.name != m_Timer) return;
	// No control: the original script errors here and nothing happens
	auto* const control = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(CONTROL_OBJECT));
	if (control) control->NotifyObject(self, m_NotifyName);
}

void GpBouncePiece::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	GpPiece::RegisterMessages(registrar);
	registrar.Register<&GpBouncePiece::OnCollisionPhantom>();
}

void GpBouncePiece::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	if (!msg.other) return;
	const auto velocity = LinearVelocity(*msg.other);
	Knockback(*msg.other, { velocity.x / m_Divisor, m_Upward, velocity.z / m_Divisor });
}

void GpAllFan::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	GpPiece::RegisterMessages(registrar);
	registrar.Register<&GpAllFan::OnCollisionPhantom>();
	registrar.Register<&GpAllFan::OnOffCollisionPhantom>();
}

void GpAllFan::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	if (!msg.other) return;
	Knockback(*msg.other, { 0.0f, 40.0f, 0.0f });
}

void GpAllFan::OnOffCollisionPhantom(Entity* self, GameMessages::OffCollisionPhantom& msg) {
	if (!msg.other) return;
	const auto velocity = LinearVelocity(*msg.other);
	Knockback(*msg.other, { velocity.x, 20.0f, velocity.z });
}

void GpCrate::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	GpPiece::RegisterMessages(registrar);
	registrar.Register<&GpCrate::OnCollisionPhantom>();
}

void GpCrate::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	// The original script reads the message's senderID where every other piece reads objectID. Taken to be the object
	// that touched the crate (the only one that can push it); not checked against the client.
	auto* const target = msg.other;
	if (!target) return;
	const auto velocity = LinearVelocity(*target);
	const auto cratePos = self->GetPosition();
	RenderComponent::PlayAnimation(target, u"push-crate");
	self->SetPosition({ cratePos.x + velocity.x / 10.0f, cratePos.y, cratePos.z + velocity.z / 10.0f });
	Game::entityManager->SerializeEntity(self);
}

void AllSpringpad::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AllSpringpad::OnCollisionPhantom>();
}

void AllSpringpad::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	if (!msg.other) return;
	const auto velocity = LinearVelocity(*msg.other);
	Knockback(*msg.other, { velocity.x, 30.0f, velocity.z });
}

void GpTrap::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpTrap::OnTimerDone>();
	registrar.Register<&GpTrap::OnCollisionPhantom>();
}

void GpTrap::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	GpPiece::OnTimerDone(self, msg);
	m_Death.OnTimerDone(self, msg);
}

void GpTrap::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	m_Death.OnCollisionPhantom(self, msg);
}
