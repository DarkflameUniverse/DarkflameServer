#include "SwitchComponent.h"
#include "ScriptMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "eTriggerEventType.h"
#include "RenderComponent.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "PetComponent.h"

std::vector<SwitchComponent*> SwitchComponent::petSwitches;

SwitchComponent::SwitchComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&SwitchComponent::OnRequestUse);
	m_Active = false;

	m_QuickBuild = m_Parent->GetComponent<QuickBuildComponent>();
}

// The level config: the reset time and the factions this responds to
void SwitchComponent::LoadConfigData() {
	m_ResetTime = m_Parent->GetVarAs<int32_t>(u"switch_reset_time");
	// Happy Flower's switch settings: "Activates by pressure" (is_pressure_switch) with "Users required to activate"
	// (switch_users_required), and "Deactivates with a timer?" (is_timed_switch), which alone shows the timer duration
	m_IsPressureSwitch = m_Parent->GetVar<bool>(u"is_pressure_switch");
	m_IsTimedSwitch = m_Parent->GetVar<bool>(u"is_timed_switch");
	if (m_Parent->HasVar(u"switch_users_required")) m_UsersRequired = std::max<uint32_t>(m_Parent->GetVarAs<uint32_t>(u"switch_users_required"), 1);


	const auto factions = GeneralUtils::SplitString(m_Parent->GetVar<std::u16string>(u"respond_to_faction"), u':');
	for (const auto& faction : factions) {
		auto factionID = GeneralUtils::TryParse<int32_t>(GeneralUtils::UTF16ToWTF8(faction));
		if (!factionID) continue;
		m_FactionsToRespondTo.push_back(factionID.value());
	}
}

SwitchComponent::~SwitchComponent() {
	const auto& iterator = std::find(petSwitches.begin(), petSwitches.end(), this);

	if (iterator != petSwitches.end()) {
		petSwitches.erase(iterator);
	}
}

void SwitchComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(m_Active);
}

bool SwitchComponent::RespondsTo(const Entity* entity) const {
	const auto* const destroyableComponent = entity->GetComponent<DestroyableComponent>();
	if (!destroyableComponent) return false;
	return std::ranges::any_of(m_FactionsToRespondTo, [destroyableComponent](const int32_t faction) {
		return destroyableComponent->HasFaction(faction);
		});
}

void SwitchComponent::EnterIfResponding(Entity* originator) {
	if (m_PetBouncer || !RespondsTo(originator)) return;
	if (IsHeldByPressure()) {
		m_UsersOnSwitch.insert(originator->GetObjectID());
		if (m_UsersOnSwitch.size() < m_UsersRequired) return;
	}
	EntityEnter(originator);
}

void SwitchComponent::Startup() {
	RegisterMsg(&SwitchComponent::MsgCollisionPhantom);
	RegisterMsg(&SwitchComponent::MsgOffCollisionPhantom);
}

bool SwitchComponent::MsgCollisionPhantom(GameMessages::CollisionPhantom& msg) {
	if (!msg.other) return false;
	EnterIfResponding(msg.other);
	return true;
}

bool SwitchComponent::MsgOffCollisionPhantom(GameMessages::OffCollisionPhantom& msg) {
	if (!msg.other) return false;
	EntityLeave(msg.other);
	return true;
}

bool SwitchComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	EnterIfResponding(event.user);
	return true;
}

void SwitchComponent::SetActive(bool active) {
	m_Active = active;

	if (m_PetBouncer != nullptr) {
		m_PetBouncer->SetPetBouncerEnabled(active);
	}
}

bool SwitchComponent::GetActive() const {
	return m_Active;
}

void SwitchComponent::EntityEnter(Entity* entity) {
	if (m_Active || !Activate(entity)) return;
	m_Timer = m_ResetTime;
	Game::entityManager->SerializeEntity(m_Parent);
}

bool SwitchComponent::Activate(Entity* entity) {
	if (m_QuickBuild && m_QuickBuild->GetState() != eQuickBuildState::COMPLETED) return false;
	m_Active = true;
	if (!m_Parent) return true;
	m_Parent->TriggerEvent(eTriggerEventType::ACTIVATED, entity);
	GameMessages::ObjectActivated activated;
	activated.target = m_Parent->GetObjectID();
	activated.activatorID = entity ? entity->GetObjectID() : LWOOBJID_EMPTY;
	activated.objectActivatedID = m_Parent->GetObjectID();
	activated.componentID = GetComponentID();
	m_Parent->HandleMsg(activated);
	for (const auto& callback : std::vector(m_ActivationCallbacks)) callback(true);

	const auto grpName = m_Parent->GetVarAsString(u"grp_name");

	if (!grpName.empty()) {
		const auto entities = Game::entityManager->GetEntitiesInGroup(grpName);

		for (auto* entity : entities) {
			entity->OnFireEventServerSide(entity, "OnActivated");
		}
	}

	if (m_PetBouncer) m_PetBouncer->GetParentEntity()->TriggerEvent(eTriggerEventType::PET_ON_SWITCH, m_PetBouncer->GetParentEntity());
	return true;
}

void SwitchComponent::PetJumped(Entity* pet, const float landingTime) {
	if (!m_PetBouncer || !RespondsTo(pet)) return;

	GameMessages::PlayFXEffect(m_Parent->GetObjectID(), 2602, u"pettriggeractive", "BounceEffect").Send(UNASSIGNED_SYSTEM_ADDRESS);
	RenderComponent::PlayAnimation(m_Parent, u"launch");
	m_PendingPetBounces.push_back({ pet->GetObjectID(), landingTime });

	if (!m_Active) Activate(pet);
}

void SwitchComponent::ReleasePetBounce(const LWOOBJID petID) {
	RenderComponent::PlayAnimation(m_Parent, u"engaged");
	if (m_PetBouncer) m_PetBouncer->PetBounce();

	// Live sent the switch up for each bounce
	if (m_Active) Deactivate();
	else Game::entityManager->SerializeEntity(m_Parent);

	auto* const pet = Game::entityManager->GetEntity(petID);
	auto* const petComponent = pet ? pet->GetComponent<PetComponent>() : nullptr;
	if (petComponent) petComponent->OnPetBounced();
}

// A pressure switch without a timer stays pressed while enough users stand on it and lets go when they step off
void SwitchComponent::EntityLeave(Entity* entity) {
	if (!IsHeldByPressure() || m_UsersOnSwitch.erase(entity->GetObjectID()) == 0) return;
	if (m_Active && m_UsersOnSwitch.size() < m_UsersRequired) Deactivate(entity);
}

void SwitchComponent::Run(float deltaTime) {
	if (!m_PendingPetBounces.empty()) {
		std::vector<LWOOBJID> landed;
		for (auto& pending : m_PendingPetBounces) {
			pending.timeLeft -= deltaTime;
			if (pending.timeLeft <= 0.0f) landed.push_back(pending.pet);
		}
		std::erase_if(m_PendingPetBounces, [](const PendingPetBounce& pending) { return pending.timeLeft <= 0.0f; });
		for (const auto pet : landed) ReleasePetBounce(pet);
	}

	if (IsHeldByPressure()) {
		// A user that is gone from the world without stepping off no longer holds the switch down
		const auto before = m_UsersOnSwitch.size();
		std::erase_if(m_UsersOnSwitch, [](const LWOOBJID id) { return Game::entityManager->GetEntity(id) == nullptr; });
		if (m_Active && m_UsersOnSwitch.size() != before && m_UsersOnSwitch.size() < m_UsersRequired) Deactivate();
		return;
	}
	// Only a switch that "Deactivates with a timer?" (is_timed_switch) resets after switch_reset_time; one without
	// stays down until something lets it go
	if (m_Active && m_IsTimedSwitch) {
		m_Timer -= deltaTime;

		if (m_Timer <= 0.0f) Deactivate();
	}
}

void SwitchComponent::Deactivate(Entity* deactivator) {
	m_Active = false;
	if (!m_Parent) return;
	m_Parent->TriggerEvent(eTriggerEventType::DEACTIVATED, m_Parent);
	GameMessages::ObjectDeactivated deactivated;
	deactivated.target = m_Parent->GetObjectID();
	deactivated.deactivatorID = (deactivator ? deactivator : m_Parent)->GetObjectID();
	deactivated.objectActivatedID = m_Parent->GetObjectID();
	m_Parent->HandleMsg(deactivated);
	for (const auto& callback : std::vector(m_ActivationCallbacks)) callback(false);

	const auto grpName = m_Parent->GetVarAsString(u"grp_name");

	if (!grpName.empty()) {
		const auto entities = Game::entityManager->GetEntitiesInGroup(grpName);

		for (auto* entity : entities) {
			entity->OnFireEventServerSide(entity, "OnDectivated");
		}
	}

	if (m_PetBouncer) m_PetBouncer->GetParentEntity()->TriggerEvent(eTriggerEventType::PET_OFF_SWITCH, m_PetBouncer->GetParentEntity());
	Game::entityManager->SerializeEntity(m_Parent);
}

Entity* SwitchComponent::GetParentEntity() const {
	return m_Parent;
}

SwitchComponent* SwitchComponent::GetClosestSwitch(NiPoint3 position) {
	float closestDistance = 0;
	SwitchComponent* closest = nullptr;

	for (SwitchComponent* petSwitch : petSwitches) {
		float distance = Vector3::DistanceSquared(petSwitch->m_Parent->GetPosition(), position);

		if (closest == nullptr || distance < closestDistance) {
			closestDistance = distance;
			closest = petSwitch;
		}
	}

	return closest;
}


void SwitchComponent::SetPetBouncer(BouncerComponent* value) {
	m_PetBouncer = value;

	if (value != nullptr) {
		m_PetBouncer->SetPetEnabled(true);
		petSwitches.push_back(this);
	}
}

BouncerComponent* SwitchComponent::GetPetBouncer() const {
	return m_PetBouncer;
}
