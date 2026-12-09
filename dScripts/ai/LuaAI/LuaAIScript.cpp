#include "LuaAIScript.h"
#include "GeneralUtils.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "CDClientManager.h"
#include "CDObjectsTable.h"
#include "CDObjectSkillsTable.h"
#include "CDSkillBehaviorTable.h"
#include "DestroyableComponent.h"
#include "MovementAIComponent.h"
#include "RenderComponent.h"
#include "ZoneFile.h"
#include "ProximityMonitorComponent.h"
#include "SkillComponent.h"
#include "eKillType.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <unordered_map>

namespace {
	// The script API calls of the shared Lua, on a DLU entity
	class EntityHost final : public LuaAI::Host {
	public:
		explicit EntityHost(Entity* self) : m_Self(self) {}

		NiPoint3 GetPosition() const override { return m_Self->GetPosition(); }
		NiQuaternion GetRotation() const override { return m_Self->GetRotation(); }

		void SetRotation(const NiQuaternion& rotation) override {
			m_Self->SetRotation(rotation);
			Game::entityManager->SerializeEntity(m_Self);
		}

		void GoTo(const NiPoint3& target, const float speed) override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (!movement) return;
			// A GoTo ends any follow
			movement->FollowTarget(LWOOBJID_EMPTY, 0.0f, speed, false);
			movement->SetHaltDistance(0.0f);
			movement->SetMaxSpeed(speed);
			movement->SetCurrentSpeed(speed);
			movement->SetDestination(target);
			moving = true;
			faceTarget = LWOOBJID_EMPTY;
		}

		void FollowTarget(const LWOOBJID target, const float radius, const float speed, const bool keepFollowing) override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (!movement) return;
			movement->FollowTarget(target, radius, speed, keepFollowing);
			moving = true;
			faceTarget = LWOOBJID_EMPTY;
		}

		// keepFacingTarget: it keeps turning to the target, degreesOff 5, until it moves again
		void FaceTarget(const LWOOBJID target) override {
			faceTarget = target;
			KeepFacing();
		}

		void KeepFacing() {
			if (faceTarget == LWOOBJID_EMPTY) return;
			const auto* const other = Game::entityManager->GetEntity(faceTarget);
			if (!other) {
				faceTarget = LWOOBJID_EMPTY;
				return;
			}
			const auto facing = QuatUtils::LookAt(m_Self->GetPosition(), other->GetPosition());
			const auto current = m_Self->GetRotation();
			const float dot = std::abs(current.w * facing.w + current.x * facing.x + current.y * facing.y + current.z * facing.z);
			// The angle between the two rotations: 2 * acos(|dot|)
			constexpr float DEGREES_OFF = 5.0f;
			if (2.0f * std::acos(std::min(dot, 1.0f)) * (180.0f / 3.14159265f) > DEGREES_OFF) SetRotation(facing);
		}

		void StopPathing() override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (movement) movement->Stop();
			moving = false;
			faceTarget = LWOOBJID_EMPTY;
		}

		void AddTimer(const std::string& name, const float time) override { m_Self->AddTimer(name, std::max(time, 0.0f)); }
		void CancelTimer(const std::string& name) override { m_Self->CancelTimer(name); }

		void SetProximityRadius(const float radius, const std::string& name) override { m_Self->SetProximityRadius(radius, name); }

		std::vector<LWOOBJID> GetProximityObjects(const std::string& name) const override {
			const auto* const proximity = m_Self->GetComponent<ProximityMonitorComponent>();
			if (!proximity) return {};
			const auto& objects = proximity->GetProximityObjects(name);
			return { objects.begin(), objects.end() };
		}

		bool Exists(const LWOOBJID object) const override { return Game::entityManager->GetEntity(object) != nullptr; }

		bool IsDead(const LWOOBJID object) const override {
			const auto* const other = Game::entityManager->GetEntity(object);
			return !other || other->GetIsDead();
		}

		bool IsSelfDead() const override { return m_Self->GetIsDead(); }

		bool IsEnemy(const LWOOBJID object) const override {
			const auto* const destroyable = m_Self->GetComponent<DestroyableComponent>();
			const auto* const other = Game::entityManager->GetEntity(object);
			return destroyable && other && destroyable->IsEnemy(other);
		}

		std::string GetObjectType(const LWOOBJID object) const override {
			const auto* const other = Game::entityManager->GetEntity(object);
			if (!other) return "";
			return CDClientManager::GetTable<CDObjectsTable>()->GetByID(other->GetLOT()).type;
		}

		std::vector<uint32_t> GetSkills() const override {
			std::vector<uint32_t> skills;
			for (const auto& row : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(m_Self->GetLOT())) skills.push_back(row.skillID);
			return skills;
		}

		float GetSkillCooldown(const uint32_t skill) const override {
			return CDClientManager::GetTable<CDSkillBehaviorTable>()->GetSkillByID(skill).cooldown;
		}

		void CastSkill(const uint32_t skill, const LWOOBJID optionalTarget) override {
			auto* const skillComponent = m_Self->GetComponent<SkillComponent>();
			if (skillComponent) skillComponent->CastSkill(skill, optionalTarget);
		}

		void SetImmunity(const bool immune) override {
			auto* const destroyable = m_Self->GetComponent<DestroyableComponent>();
			if (!destroyable) return;
			destroyable->SetIsImmune(immune);
			Game::entityManager->SerializeEntity(m_Self);
		}

		void RestoreHealth() override {
			auto* const destroyable = m_Self->GetComponent<DestroyableComponent>();
			if (!destroyable) return;
			destroyable->SetHealth(static_cast<int32_t>(destroyable->GetMaxHealth()));
			Game::entityManager->SerializeEntity(m_Self);
		}

		void SetMaxHealth(const int32_t health) override {
			auto* const destroyable = m_Self->GetComponent<DestroyableComponent>();
			if (!destroyable) return;
			destroyable->SetMaxHealth(static_cast<float>(health));
			destroyable->SetHealth(health);
			Game::entityManager->SerializeEntity(m_Self);
		}

		void PlayEmote(const std::u16string& effectType) override {
			GameMessages::PlayFXEffect effect(m_Self->GetObjectID(), -1, effectType, "");
			effect.priority = 1.5f;
			effect.Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		void DieSilently() override {
			auto* const destroyable = m_Self->GetComponent<DestroyableComponent>();
			if (destroyable) destroyable->Smash(m_Self->GetObjectID(), eKillType::SILENT);
		}

		int32_t Random(const int32_t min, const int32_t max) override {
			return std::uniform_int_distribution<int32_t>(min, max)(Game::randomEngine);
		}

		void FollowWaypoints(const std::string& path, const uint32_t start) override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (movement && !path.empty()) movement->SetPath(path, start);
		}

		void ContinueWaypoints() override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (movement) movement->ContinueWaypoints();
		}

		float GetAnimationTime(const std::u16string& animation) const override {
			return RenderComponent::GetAnimationTime(m_Self, animation);
		}

		// The actions the shared Lua hands to the object's own handlers, as the movement AI runs them
		void RunWaypointAction(const std::string& name, const std::string& value, std::optional<uint32_t>) override {
			auto* const movement = m_Self->GetComponent<MovementAIComponent>();
			if (movement) movement->RunWaypointAction(name, value == LuaAI::NO_VALUE ? "" : value);
		}

		LWOOBJID GetObjectID() const override { return m_Self->GetObjectID(); }

		// SetName: the client's object takes the name (and redraws its billboard); the name is also kept for the
		// construction of clients that load the object later
		void SetName(const std::u16string& name) override {
			m_Self->SetVar<std::string>(u"npcName", GeneralUtils::UTF16ToWTF8(name));
			GameMessages::SetName setName;
			setName.target = m_Self->GetObjectID();
			setName.name = name;
			setName.Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		bool BelongsToFaction(const LWOOBJID object, const int32_t faction) const override {
			const auto* const other = Game::entityManager->GetEntity(object);
			const auto* const destroyable = other ? other->GetComponent<DestroyableComponent>() : nullptr;
			return destroyable && destroyable->HasFaction(faction);
		}

		bool GetPointInLine(const LWOOBJID object) const override {
			const auto* const other = Game::entityManager->GetEntity(object);
			return other && other->GetVar<bool>(u"PointInLine");
		}

		void SetPointInLine(const LWOOBJID object, const bool pointInLine) override {
			auto* const other = object == m_Self->GetObjectID() ? m_Self : Game::entityManager->GetEntity(object);
			if (other) other->SetVar<bool>(u"PointInLine", pointInLine);
		}

		bool IsFollowingDone(const LWOOBJID object) const override {
			const auto* const other = Game::entityManager->GetEntity(object);
			return other && other->GetVarAsString(u"Imfollowing") == "done";
		}

		void SetImFollowing() override { m_Self->SetVar<std::u16string>(u"Imfollowing", u"true"); }

		void CustomStateEnter() override {
			auto* const script = dynamic_cast<LuaAIScript*>(m_Self->GetScript());
			if (script) script->OnTemplateCustomStateEnter(m_Self);
		}

		void CustomStateArrived() override {
			auto* const script = dynamic_cast<LuaAIScript*>(m_Self->GetScript());
			if (script) script->OnTemplateCustomStateArrived(m_Self);
		}

		// A GoTo or FollowTarget is under way: the arrival is the first frame its movement is done
		bool moving = false;
		// The FaceTarget it keeps facing
		LWOOBJID faceTarget = LWOOBJID_EMPTY;

	private:
		Entity* m_Self;
	};

	struct Brain {
		Brain(Entity* self, const LuaAI::Settings& settings, const bool managed) : host(self), machine(host, settings), managed(managed) {}
		EntityHost host;
		LuaAI::Machine machine;
		// Made for an entity the entity manager holds, so it goes once that one is gone
		bool managed;
	};

	std::unordered_map<LWOOBJID, std::unique_ptr<Brain>> g_Brains;

	Brain* GetBrain(const Entity* self) {
		const auto it = g_Brains.find(self->GetObjectID());
		return it == g_Brains.end() ? nullptr : it->second.get();
	}
};

LuaAI::Machine* LuaAIScript::GetMachine(const Entity* self) {
	auto* const brain = GetBrain(self);
	return brain ? &brain->machine : nullptr;
}

void LuaAIScript::StartLuaAI(Entity* self, const LuaAI::Settings& settings) {
	// The machines of entities that have since gone
	std::erase_if(g_Brains, [](const auto& entry) { return entry.second->managed && !Game::entityManager->GetEntity(entry.first); });
	const bool managed = Game::entityManager->GetEntity(self->GetObjectID()) == self;
	// The object's own path config, next to the Set table
	auto withConfig = settings;
	withConfig.attachedPath = self->GetVarAsString(u"attached_path");
	withConfig.hasGroupID = !self->GetVarAsString(u"groupID").empty();
	auto& brain = g_Brains[self->GetObjectID()];
	brain = std::make_unique<Brain>(self, withConfig, managed);
	// The Lua AI runs the waypoint actions and sends ContinueWaypoints itself, unless SuspendLuaMovementAI
	auto* const movement = self->GetComponent<MovementAIComponent>();
	if (movement) movement->SetScriptRunsWaypointActions(!settings.suspendLuaMovementAI);
	brain->machine.Start();
}

void LuaAIScript::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&LuaAIScript::OnProximityUpdate>();
	registrar.Register<&LuaAIScript::OnHit>();
	registrar.Register<&LuaAIScript::OnTimerDone>();
	registrar.Register<&LuaAIScript::OnDie>();
	registrar.Register<&LuaAIScript::OnNotifyObject>();
	registrar.Register<&LuaAIScript::OnFireEventServerSide>();
}

void LuaAIScript::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	auto* const brain = GetBrain(self);
	if (brain && entering && status == "ENTER") brain->machine.OnProximityEnter(entering->GetObjectID(), name);
}

void LuaAIScript::OnHit(Entity* self, GameMessages::OnHit& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	auto* const brain = GetBrain(self);
	if (brain && attacker) brain->machine.OnHit(attacker->GetObjectID());
}

void LuaAIScript::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	auto* const brain = GetBrain(self);
	if (brain && brain->machine.OnStateTimerDone(timerName)) return;
	OnLuaTimerDone(self, timerName);
}

void LuaAIScript::OnLuaTimerDone(Entity* self, const std::string& timerName) {
	auto* const brain = GetBrain(self);
	if (brain) brain->machine.OnTimerDone(timerName);
}

void LuaAIScript::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	auto* const brain = GetBrain(self);
	if (brain) brain->machine.OnDeath();
	OnLuaDie(self, killer);
}

void LuaAIScript::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	auto* const brain = GetBrain(self);
	if (brain) brain->machine.OnNotifyObject(name);
}

void LuaAIScript::OnWaypointReached(Entity* self, const uint32_t waypointIndex) {
	auto* const brain = GetBrain(self);
	if (!brain) return;
	const auto* const movement = self->GetComponent<MovementAIComponent>();
	const auto* const path = movement ? movement->GetPath() : nullptr;
	LuaAI::Arrived msg{};
	msg.wayPoint = waypointIndex;
	if (path) {
		msg.pathName = path->pathName;
		msg.isLastPoint = waypointIndex + 1 == path->pathWaypoints.size();
		// The waypoint's config in order; an empty value is nil
		if (waypointIndex < path->pathWaypoints.size() && !path->pathWaypoints[waypointIndex].actions.empty()) {
			auto& actions = msg.actions.emplace();
			for (const auto& [name, value] : path->pathWaypoints[waypointIndex].actions) {
				actions.push_back({ name, value.empty() ? LuaAI::NO_VALUE : value });
			}
		}
	}
	// The end of the path is this arrival, not another one once the movement is done
	brain->host.moving = false;
	brain->machine.OnArrived(msg);
}

void LuaAIScript::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	auto* const brain = GetBrain(self);
	if (brain) brain->machine.OnFireEvent(args);
}

void LuaAIScript::OnUpdate(Entity* self) {
	auto* const brain = GetBrain(self);
	if (!brain) return;
	// onArrived: the GoTo or follow came to a stop (not a knockback stopping it)
	const auto* const movement = self->GetComponent<MovementAIComponent>();
	if (movement && !movement->IsKnockedBack()) {
		const bool done = movement->AtFinalWaypoint();
		if (brain->host.moving && done) {
			brain->host.moving = false;
			brain->machine.OnArrived();
		} else if (!done) {
			brain->host.moving = true;
		}
	}
	brain->host.KeepFacing();
	brain->machine.Update();
}
