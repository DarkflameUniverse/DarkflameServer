#include "SwitchComponent.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "eTriggerEventType.h"
#include "RenderComponent.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"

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

void SwitchComponent::EnterIfResponding(Entity* originator) {
	const auto* const destroyableComponent = originator->GetComponent<DestroyableComponent>();
	if (!destroyableComponent) return;
	for (const auto faction : m_FactionsToRespondTo) {
		if (destroyableComponent->HasFaction(faction)) {
			if (IsHeldByPressure()) {
				m_UsersOnSwitch.insert(originator->GetObjectID());
				if (m_UsersOnSwitch.size() < m_UsersRequired) return;
			}
			EntityEnter(originator);
			break;
		}
	}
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
	if (!m_Active) {
		if (m_QuickBuild) {
			if (m_QuickBuild->GetState() != eQuickBuildState::COMPLETED) return;
		}
		m_Active = true;
		if (!m_Parent) return;
		m_Parent->TriggerEvent(eTriggerEventType::ACTIVATED, entity);
		for (const auto& callback : std::vector(m_ActivationCallbacks)) callback(true);

		const auto grpName = m_Parent->GetVarAsString(u"grp_name");

		if (!grpName.empty()) {
			const auto entities = Game::entityManager->GetEntitiesInGroup(grpName);

			for (auto* entity : entities) {
				entity->OnFireEventServerSide(entity, "OnActivated");
			}
		}

		m_Timer = m_ResetTime;

		if (m_PetBouncer != nullptr) {
			GameMessages::PlayFXEffect(m_Parent->GetObjectID(), 2602, u"pettriggeractive", "BounceEffect").Send(UNASSIGNED_SYSTEM_ADDRESS);
			// Live played "launch" here; "engaged" is played when a pet arrives on the switch
			RenderComponent::PlayAnimation(m_Parent, u"launch");
			m_PetBouncer->SetPetBouncerEnabled(true);
		} else {
			Game::entityManager->SerializeEntity(m_Parent);
		}

	}
}

// A pressure switch without a timer stays pressed while enough users stand on it and lets go when they step off
void SwitchComponent::EntityLeave(Entity* entity) {
	if (!IsHeldByPressure() || m_UsersOnSwitch.erase(entity->GetObjectID()) == 0) return;
	if (m_Active && m_UsersOnSwitch.size() < m_UsersRequired) Deactivate();
}

void SwitchComponent::Run(float deltaTime) {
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

void SwitchComponent::Deactivate() {
	m_Active = false;
	if (!m_Parent) return;
	m_Parent->TriggerEvent(eTriggerEventType::DEACTIVATED, m_Parent);
	for (const auto& callback : std::vector(m_ActivationCallbacks)) callback(false);

	const auto grpName = m_Parent->GetVarAsString(u"grp_name");

	if (!grpName.empty()) {
		const auto entities = Game::entityManager->GetEntitiesInGroup(grpName);

		for (auto* entity : entities) {
			entity->OnFireEventServerSide(entity, "OnDectivated");
		}
	}

	if (m_PetBouncer != nullptr) {
		m_PetBouncer->SetPetBouncerEnabled(false);
	} else {
		Game::entityManager->SerializeEntity(m_Parent);
	}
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
