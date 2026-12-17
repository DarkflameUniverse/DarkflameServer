#include "QuickBuildComponent.h"
#include "ScriptComponent.h"
#include "FlagComponent.h"
#include "ScriptMessages.h"
#include "CDClientManager.h"
#include "CDRebuildComponentTable.h"
#include "Entity.h"
#include "DestroyableComponent.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "QuickBuildMessages.h"
#include "SimplePhysicsComponent.h"
#include "EntityManager.h"
#include "Game.h"
#include "Logger.h"
#include "CharacterComponent.h"
#include "MissionComponent.h"
#include "InventoryComponent.h"
#include "eMissionTaskType.h"
#include "eTriggerEventType.h"
#include "eQuickBuildFailReason.h"
#include "eTerminateType.h"
#include "eGameActivity.h"

#include "dServer.h"
#include "Spawner.h"
#include "MovingPlatformComponent.h"
#include "Preconditions.h"
#include "Loot.h"
#include "TeamsComponent.h"
#include "RenderComponent.h"

#include "CppScripts.h"
#include "StringifiedEnum.h"
#include "Amf3.h"
#include "EconomyLedger.h"
#include "ObjectLoadState.h"
#include "QuickBuildMessages.h"

QuickBuildComponent::QuickBuildComponent(Entity* const entity, const int32_t componentID) : ActivityComponent{ entity, componentID } {
	RegisterMsg(&QuickBuildComponent::OnRequestUse);
	RegisterMsg(&QuickBuildComponent::MsgRebuildCancel);
	RegisterMsg(&QuickBuildComponent::MsgSetRebuildState);
	RegisterMsg(&QuickBuildComponent::MsgGetRebuildState);
	RegisterMsg(&QuickBuildComponent::MsgDisplayRebuildActivator);
	RegisterMsg(&QuickBuildComponent::MsgPlayerExit);
	RegisterMsg(&QuickBuildComponent::OnGetObjectReportInfo);
}

// The level config: the precondition and the activator's position, then the activator
// The RebuildComponent row, its activity among them (LWOQuickBuildComponent is an activity component in the client)
void QuickBuildComponent::LoadDataFromTemplate() {
	const auto componentID = m_ComponentID;
	const std::vector<CDRebuildComponent> rebCompData = CDClientManager::GetTable<CDRebuildComponentTable>()->Query([componentID](CDRebuildComponent entry) { return (entry.id == static_cast<uint32_t>(componentID)); });
	if (rebCompData.empty()) return;

	SetResetTime(rebCompData[0].reset_time);
	SetCompleteTime(rebCompData[0].complete_time);
	SetTakeImagination(rebCompData[0].take_imagination);
	SetInterruptible(rebCompData[0].interruptible);
	SetSelfActivator(rebCompData[0].self_activator);
	SetActivityId(rebCompData[0].activityID);
	SetPostImaginationCost(rebCompData[0].post_imagination_cost);
	SetTimeBeforeSmash(rebCompData[0].time_before_smash);
	LoadActivityData(rebCompData[0].activityID);
	m_HasRow = true;
}

void QuickBuildComponent::LoadConfigData() {
	const auto& checkPreconditions = m_Parent->GetCheckPrecondition();

	if (!checkPreconditions.empty()) {
		m_Precondition = new PreconditionExpression(GeneralUtils::UTF16ToWTF8(checkPreconditions));
	}

	// Should a setting that has the build activator position exist, fetch that setting here and parse it for position.
	// It is assumed that the user who sets this setting uses the correct character delimiter (character 31 or in hex 0x1F)
	auto positionAsVector = GeneralUtils::SplitString(m_Parent->GetVarAsString(u"rebuild_activators"), 0x1F);
	const auto activatorPositionValid = GeneralUtils::TryParse<NiPoint3>(positionAsVector);
	if (positionAsVector.size() == 3 && activatorPositionValid) {
		m_ActivatorPosition = activatorPositionValid.value();
	} else {
		LOG("Failed to find activator position for lot %i.  Defaulting to parents position.", m_Parent->GetLOT());
		m_ActivatorPosition = m_Parent->GetPosition();
	}

	// The level's rebuild_reset_time replaces the row's whenever it is set, 0 included (the client reads the row's
	// reset_time only without the key); 0 or less: a built one never falls apart on a timer
	if (m_Parent->HasVar(u"rebuild_reset_time")) SetResetTime(m_Parent->GetVar<float>(u"rebuild_reset_time"));

	// A choice build's pick: its choice build starts it for the player who picked it, so it has no activator
	m_IsChoiceBuild = m_Parent->GetVar<bool>(u"is_ChoiceBuild");

	m_SingleBuild = m_Parent->GetVar<bool>(u"quickbuild_single_build");
	if (m_SingleBuild) {
		m_SingleBuildFlag = m_Parent->GetVar<int32_t>(u"quickbuild_single_build_player_flag");
		m_SingleBuildShared = m_Parent->GetVar<bool>(u"quickbuild_single_build_shared");
	}

	// qbStrtBlt: the quickbuild is there built from the start, with no activator until it is open
	if (m_Parent->GetVar<bool>(u"qbStrtBlt")) {
		m_State = eQuickBuildState::COMPLETED;
		m_StateDirty = true;
	} else {
		// The activator is spawned as it was before the row loaded in LoadDataFromTemplate: without looking at
		// self_activator (unchanged behaviour; whether live made activators for self-activating quickbuilds is unchecked)
		const bool selfActivator = m_SelfActivator;
		m_SelfActivator = false;
		SpawnActivator();
		m_SelfActivator = selfActivator;
	}

	// The level's settings over the row's
	if (!m_HasRow) return;

	// The level's activityID replaces the template's. The client (LWOQuickBuildComponent::LoadDataFromTemplate)
	// reads RebuildComponent.activityID over it only when actIDovrd is false, and actIDovrd left out means "the level
	// has an activityID" (LWOActivityComponent::Startup), so the level's wins, as live: the AM Center draw bridge
	// (LOT 12047: level activityID 12047 without actIDovrd, template activity 6, the quickbuild rewards) dropped no
	// loot in 4 of 4 live completions. Every quickbuild the levels set actIDovrd=0 on has the template's activityID
	// as its level activityID, so not reading actIDovrd changes nothing.
	const auto activityID = m_Parent->GetVar<int32_t>(u"activityID");
	if (activityID > 0) {
		SetActivityId(activityID);
		Loot::CacheMatrix(activityID);
	}

	// The level's tmeSmsh and compTime replace the row's whenever they are set, as rebuild_reset_time does
	if (m_Parent->HasVar(u"tmeSmsh")) SetTimeBeforeSmash(m_Parent->GetVar<float>(u"tmeSmsh"));
	if (m_Parent->HasVar(u"compTime")) SetCompleteTime(m_Parent->GetVar<float>(u"compTime"));
}

void QuickBuildComponent::Startup() {
	UpdateNavmesh();
}

void QuickBuildComponent::UpdateNavmesh() const {
	if (auto* const simplePhysics = m_Parent->GetComponent<SimplePhysicsComponent>()) {
		simplePhysics->SetNavmeshSolid(m_State == eQuickBuildState::COMPLETED);
	}
}

bool QuickBuildComponent::IsSingleBuildDoneFor(const Entity& player) const {
	if (!m_SingleBuild || m_SingleBuildFlag == 0) return false;
	const auto* const flags = player.GetComponent<FlagComponent>();
	return flags && flags->GetFlag(static_cast<uint32_t>(m_SingleBuildFlag));
}

QuickBuildComponent::~QuickBuildComponent() {
	delete m_Precondition;

	Entity* builder = GetBuilder();
	if (builder) {
		CancelQuickBuild(builder, eQuickBuildFailReason::BUILD_ENDED, true);
	}

	DespawnActivator();
}

void QuickBuildComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (m_Parent->GetComponent(eReplicaComponentType::DESTROYABLE) == nullptr) {
		if (bIsInitialUpdate) {
			outBitStream.Write(false);
		}

		outBitStream.Write(false);

		outBitStream.Write(false);
	}

	// Live wrote the activity's players (the builder) only together with the state block: both (1,620 live updates)
	// or neither (5,654)
	const bool writeState = m_StateDirty || bIsInitialUpdate;
	outBitStream.Write(writeState);
	if (writeState) {
		Entity* builder = GetBuilder();

		if (builder) {
			outBitStream.Write<uint32_t>(1);
			outBitStream.Write(builder->GetObjectID());

			for (int i = 0; i < 10; i++) {
				outBitStream.Write(0.0f);
			}
		} else {
			outBitStream.Write<uint32_t>(0);
		}
	}

	outBitStream.Write(writeState);
	if (writeState) {
		outBitStream.Write(m_State);

		outBitStream.Write(m_ShowResetEffect);
		outBitStream.Write(m_Activator != nullptr);

		outBitStream.Write(m_Timer);
		outBitStream.Write(m_TimerIncomplete);

		if (bIsInitialUpdate) {
			// A choice build's pick: the flag, then its reset time (seconds), which the client reads only after a true flag
			outBitStream.Write(m_IsChoiceBuild);
			if (m_IsChoiceBuild) outBitStream.Write(m_ResetTime);
			outBitStream.Write(m_ActivatorPosition);
			outBitStream.Write(m_RepositionPlayer);
		}
		if (!bIsInitialUpdate) m_StateDirty = false;
	}
}

void QuickBuildComponent::Run(float deltaTime) {
	SetActivator(GetActivator());

	switch (m_State) {
	case eQuickBuildState::OPEN: {
		SpawnActivator();
		m_TimeBeforeDrain = 0;

		auto* spawner = m_Parent->GetSpawner();
		const bool isSmashGroup = spawner != nullptr ? spawner->GetIsSpawnSmashGroup() : false;

		if (isSmashGroup) {
			ModifyIncompleteTimer(deltaTime);

			// For reset times < 0 this has to be handled manually
			if (m_TimeBeforeSmash > 0) {
				if (m_TimerIncomplete >= m_TimeBeforeSmash - 4.0f && !m_ShowResetEffect) {
					SetShowResetEffect(true);

					Game::entityManager->SerializeEntity(m_Parent);
				}

				if (m_TimerIncomplete >= m_TimeBeforeSmash) {
					m_Builder = LWOOBJID_EMPTY;

					GameMessages::Die die;
					die.target = m_Parent->GetObjectID();
					die.bClientDeath = false;
					die.bSpawnLoot = true;
					die.killerID = LWOOBJID_EMPTY;
					die.Send(UNASSIGNED_SYSTEM_ADDRESS);

					ResetQuickBuild(false);
				}
			}
		}

		break;
	}
	case eQuickBuildState::COMPLETED: {
		ModifyTimer(deltaTime);

		// For reset times < 0 this has to be handled manually
		if (m_ResetTime > 0) {
			if (m_Timer >= m_ResetTime - 4.0f && !m_ShowResetEffect) {
				SetShowResetEffect(true);

				Game::entityManager->SerializeEntity(m_Parent);
			}

			if (m_Timer >= m_ResetTime) {

				GameMessages::Die die;
				die.target = m_Parent->GetObjectID();
				die.bClientDeath = false;
				die.bSpawnLoot = true;
				die.directionRelative_Force = 7.0f;
				die.killerID = LWOOBJID_EMPTY;
				die.Send(UNASSIGNED_SYSTEM_ADDRESS);

				ResetQuickBuild(false);
			}
		}
		break;
	}
	case eQuickBuildState::BUILDING:
	{
		Entity* builder = GetBuilder();

		if (!builder) {
			ResetQuickBuild(false);

			return;
		}

		m_TimeBeforeDrain -= deltaTime;
		ModifyTimer(deltaTime);
		SetIncompleteTimer(0.0f);
		SetShowResetEffect(false);

		if (m_TimeBeforeDrain <= 0.0f) {
			m_TimeBeforeDrain = m_CompleteTime / static_cast<float>(m_TakeImagination);

			DestroyableComponent* destComp = builder->GetComponent<DestroyableComponent>();
			if (!destComp) break;

			++m_DrainedImagination;
			const int32_t imaginationCostRemaining = m_TakeImagination - m_DrainedImagination;

			const int32_t newImagination = destComp->GetImagination() - 1;
			destComp->SetImagination(newImagination);
			Game::entityManager->SerializeEntity(builder);

			if (newImagination <= 0 && imaginationCostRemaining > 0) {
				CancelQuickBuild(builder, eQuickBuildFailReason::OUT_OF_IMAGINATION, true);
				break;
			}
		}

		if (m_Timer >= m_CompleteTime && m_DrainedImagination >= m_TakeImagination) {
			CompleteQuickBuild(builder);
		}

		break;
	}
	case eQuickBuildState::INCOMPLETE: {
		ModifyIncompleteTimer(deltaTime);

		// For reset times < 0 this has to be handled manually
		if (m_TimeBeforeSmash > 0) {
			if (m_TimerIncomplete >= m_TimeBeforeSmash - 4.0f && !m_ShowResetEffect) {
				SetShowResetEffect(true);

				Game::entityManager->SerializeEntity(m_Parent);
			}

			if (m_TimerIncomplete >= m_TimeBeforeSmash) {
				m_Builder = LWOOBJID_EMPTY;

				GameMessages::Die die;
				die.target = m_Parent->GetObjectID();
				die.bClientDeath = false;
				die.bSpawnLoot = true;
				die.killerID = LWOOBJID_EMPTY;
				die.Send(UNASSIGNED_SYSTEM_ADDRESS);

				ResetQuickBuild(false);
			}
		}
		break;
	}
	case eQuickBuildState::RESETTING: break;
	}
}

bool QuickBuildComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	if (GetBuilder() != nullptr || m_State == eQuickBuildState::COMPLETED) {
		return true;
	}

	if (m_Precondition != nullptr && !m_Precondition->Check(originator)) {
		return true;
	}

	if (originator && IsSingleBuildDoneFor(*originator)) return true;

	StartQuickBuild(originator);
	return true;
}

void QuickBuildComponent::SpawnActivator() {
	if (m_IsChoiceBuild) return;
	if (!m_SelfActivator || m_ActivatorPosition != NiPoint3Constant::ZERO) {
		if (!m_Activator) {
			EntityInfo info;

			info.lot = 6604;
			info.spawnerID = m_Parent->GetObjectID();
			info.pos = m_ActivatorPosition == NiPoint3Constant::ZERO ? m_Parent->GetPosition() : m_ActivatorPosition;

			SetActivator(Game::entityManager->CreateEntity(info, nullptr, m_Parent));
			if (m_Activator) {
				m_ActivatorId = m_Activator->GetObjectID();
				Game::entityManager->ConstructEntity(m_Activator);
			}

			Game::entityManager->SerializeEntity(m_Parent);
		}
	}
}

void QuickBuildComponent::DespawnActivator() {
	if (m_Activator) {
		Game::entityManager->DestructEntity(m_Activator);

		m_Activator->ScheduleKillAfterUpdate();

		SetActivator(nullptr);

		m_ActivatorId = LWOOBJID_EMPTY;
	}
}

Entity* QuickBuildComponent::GetActivator() const {
	return Game::entityManager->GetEntity(m_ActivatorId);
}

NiPoint3 QuickBuildComponent::GetActivatorPosition() const noexcept {
	return m_ActivatorPosition;
}

float QuickBuildComponent::GetResetTime() const noexcept {
	return m_ResetTime;
}

float QuickBuildComponent::GetCompleteTime() const noexcept {
	return m_CompleteTime;
}

int32_t QuickBuildComponent::GetTakeImagination() const noexcept {
	return m_TakeImagination;
}

bool QuickBuildComponent::GetInterruptible() const noexcept {
	return m_Interruptible;
}

bool QuickBuildComponent::GetSelfActivator() const noexcept {
	return m_SelfActivator;
}

std::vector<int32_t> QuickBuildComponent::GetCustomModules() const noexcept {
	return m_CustomModules;
}

int32_t QuickBuildComponent::GetActivityId() const noexcept {
	return m_ActivityId;
}

int32_t QuickBuildComponent::GetPostImaginationCost() const noexcept {
	return m_PostImaginationCost;
}

float QuickBuildComponent::GetTimeBeforeSmash() const noexcept {
	return m_TimeBeforeSmash;
}

eQuickBuildState QuickBuildComponent::GetState() const noexcept {
	return m_State;
}

Entity* QuickBuildComponent::GetBuilder() const {
	auto* const builder = Game::entityManager->GetEntity(m_Builder);

	return builder;
}

bool QuickBuildComponent::GetRepositionPlayer() const noexcept {
	return m_RepositionPlayer;
}

void QuickBuildComponent::SetActivatorPosition(const NiPoint3& value) noexcept {
	m_ActivatorPosition = value;
}

void QuickBuildComponent::SetResetTime(const float value) noexcept {
	m_ResetTime = value;
}

void QuickBuildComponent::SetCompleteTime(const float value) noexcept {
	if (value < 0) {
		m_CompleteTime = 4.5f;
	} else {
		m_CompleteTime = value;
	}
}

void QuickBuildComponent::SetTakeImagination(const int32_t value) noexcept {
	m_TakeImagination = value;
}

void QuickBuildComponent::SetInterruptible(const bool value) noexcept {
	m_Interruptible = value;
}

void QuickBuildComponent::SetSelfActivator(const bool value) noexcept {
	m_SelfActivator = value;
}

void QuickBuildComponent::SetCustomModules(const std::vector<int32_t>& value) noexcept {
	m_CustomModules = value;
}

void QuickBuildComponent::SetActivityId(const int32_t value) noexcept {
	m_ActivityId = value;
}

void QuickBuildComponent::SetPostImaginationCost(const int32_t value) noexcept {
	m_PostImaginationCost = value;
}

void QuickBuildComponent::SetTimeBeforeSmash(const float value) noexcept {
	if (value < 0) {
		m_TimeBeforeSmash = 10.0f;
	} else {
		m_TimeBeforeSmash = value;
	}
}

void QuickBuildComponent::SetRepositionPlayer(const bool value) noexcept {
	m_RepositionPlayer = value;
}

void QuickBuildComponent::StartQuickBuild(Entity* const user) {
	if (m_State == eQuickBuildState::OPEN || m_State == eQuickBuildState::COMPLETED || m_State == eQuickBuildState::INCOMPLETE) {
		m_Builder = user->GetObjectID();

		auto* character = user->GetComponent<CharacterComponent>();
		if (character) character->SetCurrentActivity(eGameActivity::QUICKBUILDING);

		Game::entityManager->SerializeEntity(user);

		GameMessages::RebuildNotifyState notifyState;
		notifyState.target = m_Parent->GetObjectID();
		notifyState.prevState = m_State;
		notifyState.state = eQuickBuildState::BUILDING;
		notifyState.player = user->GetObjectID();
		notifyState.Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::EnableRebuild enableRebuild;
		enableRebuild.target = m_Parent->GetObjectID();
		enableRebuild.bEnable = true;
		enableRebuild.bFail = false;
		enableRebuild.bSuccess = false;
		enableRebuild.eFailReason = eQuickBuildFailReason::NOT_GIVEN;
		enableRebuild.fDuration = 0.0f;
		enableRebuild.user = user->GetObjectID();
		enableRebuild.Send(UNASSIGNED_SYSTEM_ADDRESS);

		SetState(eQuickBuildState::BUILDING);
		Game::entityManager->SerializeEntity(m_Parent);

		TakeItemCosts(*user);

		auto* movingPlatform = m_Parent->GetComponent<MovingPlatformComponent>();
		if (movingPlatform != nullptr) {
			movingPlatform->OnQuickBuildInitilized();
		}

		GameMessages::RebuildStart rebuildStart;
		rebuildStart.user = user;
		m_Parent->HandleMsg(rebuildStart);

		// Notify scripts and possible subscribers
		NotifyScriptOfState();
		for (const auto& cb : m_QuickBuildStateCallbacks)
			cb(m_State);
	}
}

void QuickBuildComponent::CompleteQuickBuild(Entity* const user) {
	if (!user) return;

	auto* characterComponent = user->GetComponent<CharacterComponent>();
	if (characterComponent != nullptr) {
		characterComponent->SetCurrentActivity(eGameActivity::NONE);
		EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::QUICKBUILDS_COMPLETED, m_Parent->GetLOT(), m_Parent->GetPosition(), 1, user);
	} else {
		LOG("Some user tried to finish the rebuild but they didn't have a character somehow.");
		return;
	}

	Game::entityManager->SerializeEntity(user);

	GameMessages::RebuildNotifyState notifyState;
	notifyState.target = m_Parent->GetObjectID();
	notifyState.prevState = m_State;
	notifyState.state = eQuickBuildState::COMPLETED;
	notifyState.player = user->GetObjectID();
	notifyState.Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect fx(m_Parent->GetObjectID(), 507, u"create", "BrickFadeUpVisCompleteEffect");
	fx.priority = 0.4f;
	fx.Send(UNASSIGNED_SYSTEM_ADDRESS);
	// Live: RebuildNotifyState(Completed), the effect, then QuickBuildsCompleted, then EnableRebuild
	characterComponent->TrackQuickBuildComplete();
	GameMessages::EnableRebuild enableRebuild;
	enableRebuild.target = m_Parent->GetObjectID();
	enableRebuild.bEnable = false;
	enableRebuild.bFail = false;
	enableRebuild.bSuccess = true;
	enableRebuild.eFailReason = eQuickBuildFailReason::NOT_GIVEN;
	// Live sent no duration on success (744 of 744); cancels carry the time spent building.
	enableRebuild.fDuration = 0.0f;
	enableRebuild.user = user->GetObjectID();
	enableRebuild.Send(UNASSIGNED_SYSTEM_ADDRESS);
	characterComponent->SendZoneStatisticIncrement(u"QuickBuildsCompleted");
	GameMessages::TerminateInteraction(user->GetObjectID(), eTerminateType::FROM_INTERACTION, m_Parent->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);


	SetState(eQuickBuildState::COMPLETED);
	SetTimer(0.0f);
	m_DrainedImagination = 0;

	Game::entityManager->SerializeEntity(m_Parent);

	// The items taken when the build started are used up
	m_TakenItems.clear();
	m_TakenItemsFrom = LWOOBJID_EMPTY;

	DespawnActivator();

	// Set owner override so that entities smashed by this quickbuild will result in the builder getting rewards.
	m_Parent->SetOwnerOverride(user->GetObjectID());

	auto* builder = GetBuilder();

	if (builder) {
		const auto* const team = TeamsComponent::GetTeam(builder);
		if (team) {
			for (const auto memberId : team->GetMembers()) { // progress missions for all team members
				auto* member = Game::entityManager->GetEntity(memberId);
				if (member) {
					auto* missionComponent = member->GetComponent<MissionComponent>();
					if (missionComponent) missionComponent->Progress(eMissionTaskType::ACTIVITY, m_ActivityId);
				}
			}
		} else {
			auto* missionComponent = builder->GetComponent<MissionComponent>();
			if (missionComponent) missionComponent->Progress(eMissionTaskType::ACTIVITY, m_ActivityId);
		}
		Loot::DropActivityLoot(builder, m_Parent->GetObjectID(), m_ActivityId, 1);
	}

	// A built platform sets off before the scripts hear of it, so a script that stops it (live's L_AG_QB_ELEVATOR and
	// L_PROP_PLATFORM stop theirs) keeps it stopped
	auto* movingPlatform = m_Parent->GetComponent<MovingPlatformComponent>();
	if (movingPlatform != nullptr) {
		movingPlatform->OnCompleteQuickBuild();
	}

	// Notify scripts
	m_Parent->GetScript()->OnQuickBuildComplete(m_Parent, user);
	NotifyScriptOfState();

	// Notify subscribers
	for (const auto& callback : m_QuickBuildStateCallbacks)
		callback(m_State);
	for (const auto& callback : m_QuickBuildCompleteCallbacks)
		callback(user);

	m_Parent->TriggerEvent(eTriggerEventType::REBUILD_COMPLETE, user);

	// Set flag
	auto* const flagComponent = user->GetComponent<FlagComponent>();

	// A single build's flag for its builder (the client sends the same SetFlag; with _shared every player's client
	// sends its own)
	if (flagComponent != nullptr && GetSingleBuildFlag() != 0) flagComponent->SetFlag(GetSingleBuildFlag(), true);
	RenderComponent::PlayAnimation(user, u"rebuild-celebrate", 1.09f);
}

void QuickBuildComponent::ResetQuickBuild(const bool failed) {
	Entity* builder = GetBuilder();

	if (m_State == eQuickBuildState::BUILDING && builder) {
		GameMessages::EnableRebuild enableRebuild;
		enableRebuild.target = m_Parent->GetObjectID();
		enableRebuild.bEnable = false;
		enableRebuild.bFail = false;
		enableRebuild.bSuccess = failed;
		enableRebuild.eFailReason = eQuickBuildFailReason::NOT_GIVEN;
		enableRebuild.fDuration = m_ResetTime;
		enableRebuild.user = builder->GetObjectID();
		enableRebuild.Send(UNASSIGNED_SYSTEM_ADDRESS);

		if (failed) {
			RenderComponent::PlayAnimation(builder, u"rebuild-fail");
		}
	}

	GameMessages::RebuildNotifyState notifyState;
	notifyState.target = m_Parent->GetObjectID();
	notifyState.prevState = m_State;
	notifyState.state = eQuickBuildState::RESETTING;
	notifyState.player = LWOOBJID_EMPTY;
	notifyState.Send(UNASSIGNED_SYSTEM_ADDRESS);

	RefundItemCosts();

	SetState(eQuickBuildState::RESETTING);
	SetTimer(0.0f);
	SetIncompleteTimer(0.0f);
	SetShowResetEffect(false);
	m_DrainedImagination = 0;

	Game::entityManager->SerializeEntity(m_Parent);

	// Notify scripts and possible subscribers
	NotifyScriptOfState();
	for (const auto& cb : m_QuickBuildStateCallbacks)
		cb(m_State);

	m_Parent->ScheduleKillAfterUpdate();

	if (m_Activator) {
		m_Activator->ScheduleKillAfterUpdate();
	}
}

void QuickBuildComponent::CancelQuickBuild(Entity* const entity, const eQuickBuildFailReason failReason, const bool skipChecks) {
	if (m_State != eQuickBuildState::COMPLETED || skipChecks) {

		m_Builder = LWOOBJID_EMPTY;

		const auto entityID = entity != nullptr ? entity->GetObjectID() : LWOOBJID_EMPTY;

		// Notify the client that a state has changed
		GameMessages::RebuildNotifyState notifyState;
		notifyState.target = m_Parent->GetObjectID();
		notifyState.prevState = m_State;
		notifyState.state = eQuickBuildState::INCOMPLETE;
		notifyState.player = entityID;
		notifyState.Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::EnableRebuild enableRebuild;
		enableRebuild.target = m_Parent->GetObjectID();
		enableRebuild.bEnable = false;
		enableRebuild.bFail = true;
		enableRebuild.bSuccess = false;
		enableRebuild.eFailReason = failReason;
		enableRebuild.fDuration = m_Timer;
		enableRebuild.user = entityID;
		enableRebuild.Send(UNASSIGNED_SYSTEM_ADDRESS);

		// Now terminate any interaction with the rebuild
		GameMessages::TerminateInteraction(entityID, eTerminateType::FROM_INTERACTION, m_Parent->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
		GameMessages::TerminateInteraction(m_Parent->GetObjectID(), eTerminateType::FROM_INTERACTION, m_Parent->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);

		// Now update the component itself
		SetState(eQuickBuildState::INCOMPLETE);

		RefundItemCosts();

		// Notify scripts and possible subscribers
		NotifyScriptOfState();
		for (const auto& cb : m_QuickBuildStateCallbacks)
			cb(m_State);

		Game::entityManager->SerializeEntity(m_Parent);
	}

	if (!entity) return;

	CharacterComponent* characterComponent = entity->GetComponent<CharacterComponent>();
	if (characterComponent) {
		characterComponent->SetCurrentActivity(eGameActivity::NONE);
		Game::entityManager->SerializeEntity(entity);
	}
}

bool QuickBuildComponent::MsgPlayerExit(GameMessages::PlayerExit& msg) {
	if (!msg.player || m_State != eQuickBuildState::BUILDING || m_Builder != msg.player->GetObjectID()) return false;
	CancelQuickBuild(msg.player, eQuickBuildFailReason::BUILD_ENDED, true);
	return false;
}

void QuickBuildComponent::TakeItemCosts(Entity& user) {
	RefundItemCosts();
	if (!m_Precondition) return;

	auto* const inventoryComponent = user.GetComponent<InventoryComponent>();
	if (!inventoryComponent) return;

	// Live took the precondition items (for example the FV Stone Warrior pedestal's 5 Maelstrom Infected Bricks)
	// when the build started and gave them back when it was cancelled. The removal names the quickbuild as its loot
	// source (Quickbuild, the quickbuild's object ID), as live's did.
	const ItemRemovalSource removalSource{ eLootSourceType::QUICKBUILD, m_Parent->GetObjectID() };
	for (const auto& cost : m_Precondition->GetItemCosts(&user)) {
		if (inventoryComponent->RemoveItem(cost.lot, cost.count, eInventoryType::ALL, false, false, removalSource)) m_TakenItems.push_back(cost);
	}
	if (!m_TakenItems.empty()) m_TakenItemsFrom = user.GetObjectID();
}

void QuickBuildComponent::RefundItemCosts() {
	if (m_TakenItems.empty()) return;

	auto* const taker = Game::entityManager->GetEntity(m_TakenItemsFrom);
	auto* const inventoryComponent = taker ? taker->GetComponent<InventoryComponent>() : nullptr;
	if (inventoryComponent) {
		for (const auto& cost : m_TakenItems) inventoryComponent->AddItem(cost.lot, cost.count, eLootSourceType::QUICKBUILD);
	} else {
		LOG("Quickbuild %llu could not give back the items it took from %llu", m_Parent->GetObjectID(), m_TakenItemsFrom);
	}

	m_TakenItems.clear();
	m_TakenItemsFrom = LWOOBJID_EMPTY;
}

void QuickBuildComponent::AddQuickBuildCompleteCallback(const std::function<void(Entity* user)>& callback) {
	m_QuickBuildCompleteCallbacks.push_back(callback);
}

void QuickBuildComponent::AddQuickBuildStateCallback(const std::function<void(eQuickBuildState state)>& callback) {
	m_QuickBuildStateCallbacks.push_back(callback);
}

bool QuickBuildComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& quickbuild = reportInfo.info->PushDebug("Quick Build");
	quickbuild.PushDebug<AMFStringValue>("State") = StringifiedEnum::ToString(m_State).data();
	quickbuild.PushDebug<AMFDoubleValue>("Timer") = m_Timer;
	quickbuild.PushDebug<AMFDoubleValue>("Timer Incomplete") = m_TimerIncomplete;
	quickbuild.PushDebug("Activator Position").PushDebug(m_ActivatorPosition);
	quickbuild.PushDebug<AMFStringValue>("Activator ID", "LWOOBJID") = std::to_string(m_ActivatorId);
	quickbuild.PushDebug<AMFBoolValue>("Show Reset Effect") = m_ShowResetEffect;
	quickbuild.PushDebug<AMFDoubleValue>("Taken") = m_Taken;
	quickbuild.PushDebug<AMFDoubleValue>("Reset Time") = m_ResetTime;
	quickbuild.PushDebug<AMFDoubleValue>("Complete Time") = m_CompleteTime;
	quickbuild.PushDebug<AMFIntValue>("Take Imagination") = m_TakeImagination;
	quickbuild.PushDebug<AMFBoolValue>("Interruptible") = m_Interruptible;
	quickbuild.PushDebug<AMFBoolValue>("Self Activator") = m_SelfActivator;
	auto& modules = quickbuild.PushDebug("Custom Modules");
	for (const auto cmodule : m_CustomModules) modules.PushDebug<AMFIntValue>("Module") = cmodule;
	quickbuild.PushDebug<AMFIntValue>("Activity Id") = m_ActivityId;
	quickbuild.PushDebug<AMFIntValue>("Post Imagination Cost") = m_PostImaginationCost;
	quickbuild.PushDebug<AMFDoubleValue>("Time Before Smash") = m_TimeBeforeSmash;
	quickbuild.PushDebug<AMFDoubleValue>("Time Before Drain") = m_TimeBeforeDrain;
	quickbuild.PushDebug<AMFIntValue>("Drained Imagination") = m_DrainedImagination;
	quickbuild.PushDebug<AMFBoolValue>("Reposition Player") = m_RepositionPlayer;
	quickbuild.PushDebug<AMFDoubleValue>("Soft Timer") = m_SoftTimer;
	quickbuild.PushDebug<AMFStringValue>("Builder", "LWOOBJID") = std::to_string(m_Builder);
	return true;
}

void QuickBuildComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto quickBuildComponentID = state.GetComponentID(eReplicaComponentType::QUICK_BUILD);
	if (quickBuildComponentID > 0) {
		entity.AddComponent<QuickBuildComponent>(quickBuildComponentID);

		// A quick build without a destroyable gets one (componentID -1) and is smashable, as the client makes it
		// (DoObjectComponentLoad); live: health 1 / 1.0, armor 1 / 0, faction -1, smashable (AG LOT 7804)
		if (!entity.HasComponent(eReplicaComponentType::DESTROYABLE)) {
			entity.AddComponent<DestroyableComponent>(-1, true);
		}
	}
}

bool QuickBuildComponent::MsgRebuildCancel(GameMessages::NetGameMsgEvent<GameMessages::RebuildCancel>& event) {
	auto* const player = Game::entityManager->GetEntity(event.msg.userID);
	// A client lets go of its own build: the player it names is the player that sent it
	if (event.IsFromClient() && (!player || player != event.sender)) return false;
	// A build another player is doing is theirs to cancel (a cancel after the build is done, or when no one builds, goes on as before)
	if (event.IsFromClient() && m_Builder != LWOOBJID_EMPTY && m_Builder != event.msg.userID) return false;

	// The build's scripts hear it (onRebuildCancel) before it falls apart
	ScriptComponent::Forward(*m_Parent, event);
	CancelQuickBuild(player, eQuickBuildFailReason::CANCELED_EARLY);
	return true;
}


bool QuickBuildComponent::MsgSetRebuildState(GameMessages::SetRebuildState& msg) {
	const auto state = static_cast<eQuickBuildState>(msg.iState);
	if (state == m_State) return true;
	if (state == eQuickBuildState::COMPLETED && m_State == eQuickBuildState::BUILDING) {
		if (auto* const builder = GetBuilder()) {
			CompleteQuickBuild(builder);
			return true;
		}
	}

	GameMessages::RebuildNotifyState notifyState;
	notifyState.target = m_Parent->GetObjectID();
	notifyState.prevState = m_State;
	notifyState.state = state;
	notifyState.player = LWOOBJID_EMPTY;
	notifyState.Send(UNASSIGNED_SYSTEM_ADDRESS);

	SetState(state);
	SetTimer(0.0f);
	SetIncompleteTimer(0.0f);
	SetShowResetEffect(false);
	m_DrainedImagination = 0;
	if (state == eQuickBuildState::COMPLETED) DespawnActivator();
	Game::entityManager->SerializeEntity(m_Parent);

	NotifyScriptOfState();
	for (const auto& callback : m_QuickBuildStateCallbacks) callback(m_State);
	return true;
}

void QuickBuildComponent::NotifyScriptOfState() {
	GameMessages::NetGameMsgEvent<GameMessages::RebuildNotifyState> notify;
	notify.msg.target = m_Parent->GetObjectID();
	notify.msg.state = m_State;
	notify.target = m_Parent->GetObjectID();
	m_Parent->HandleMsg(notify);
}

bool QuickBuildComponent::MsgGetRebuildState(GameMessages::GetRebuildState& msg) {
	msg.iState = static_cast<int32_t>(GetState());
	return true;
}

bool QuickBuildComponent::MsgDisplayRebuildActivator(GameMessages::DisplayRebuildActivator& msg) {
	if (msg.bShow) {
		SpawnActivator();
	} else {
		DespawnActivator();
		Game::entityManager->SerializeEntity(m_Parent);
	}
	return true;
}
