#include "ZoneAgProperty.h"
#include "FlagComponent.h"
#include "GeneralUtils.h"
#include "BossSpiderQueenEnemyServer.h"
#include "EntityManager.h"
#include "Character.h"
#include "Entity.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "dZoneManager.h"
#include "RenderComponent.h"
#include "MissionComponent.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"

void ZoneAgProperty::SetGameVariables(Entity* self) {
	self->SetVar<std::string>(GuardGroup, "Guard");
	self->SetVar<std::string>(PropertyPlaqueGroup, "PropertyPlaque");
	self->SetVar<std::string>(PropertyVendorGroup, "PropertyVendor");
	self->SetVar<std::string>(PropertyBorderGroup, "PropertyBorder");
	self->SetVar<std::string>(LandTargetGroup, "Land_Target");
	self->SetVar<std::string>(SpiderScreamGroup, "Spider_Scream");
	self->SetVar<std::vector<std::string>>(ROFTargetsGroup, { "ROF_Targets_00", "ROF_Targets_01", "ROF_Targets_02", "ROF_Targets_03", "ROF_Targets_04" });
	self->SetVar<std::string>(SpiderEggsGroup, "SpiderEggs");
	self->SetVar<std::string>(RocksGroup, "Rocks");
	self->SetVar<std::string>(EnemiesGroup, "SpiderBoss");
	self->SetVar<std::vector<std::string>>(ZoneVolumesGroup, { "Zone1Vol", "Zone2Vol", "Zone3Vol", "Zone4Vol", "Zone5Vol", "Zone6Vol", "Zone7Vol", "Zone8Vol", "AggroVol", "TeleVol" });
	self->SetVar<std::string>(FXManagerGroup, "FXObject");

	self->SetVar<std::string>(EnemiesSpawner, "SpiderBoss");
	self->SetVar<std::vector<std::string>>(BossSensorSpawner, { "Zone1Vol", "Zone2Vol", "Zone3Vol", "Zone4Vol", "Zone5Vol", "Zone6Vol", "Zone7Vol", "Zone8Vol", "RFS_Targets", "AggroVol", "TeleVol" });
	self->SetVar<std::string>(LandTargetSpawner, "Land_Target");
	self->SetVar<std::string>(SpiderScreamSpawner, "Spider_Scream");
	self->SetVar<std::vector<std::string>>(ROFTargetsSpawner, { "ROF_Targets_00", "ROF_Targets_01", "ROF_Targets_02", "ROF_Targets_03", "ROF_Targets_04" });
	self->SetVar<std::string>(PropertyMGSpawner, "PropertyGuard");
	self->SetVar<std::string>(FXManagerSpawner, "FXObject");
	self->SetVar<std::string>(PropObjsSpawner, "BankObj");
	self->SetVar<std::string>(SpiderEggsSpawner, "SpiderEggs");
	self->SetVar<std::string>(RocksSpawner, "Rocks");
	self->SetVar<std::vector<std::string>>(AmbientFXSpawner, { "BirdFX", "SunBeam" });
	self->SetVar<std::vector<std::string>>(SpiderRocketSpawner, { "SpiderRocket_Bot", "SpiderRocket_Mid", "SpiderRocket_Top" });
	self->SetVar<std::string>(MailboxSpawner, "Mailbox");
	self->SetVar<std::string>(LauncherSpawner, "Launcher");
	self->SetVar<std::string>(InstancerSpawner, "Instancer");

	self->SetVar<int32_t>(defeatedProperyFlag, 71);
	self->SetVar<int32_t>(placedModelFlag, 73);
	self->SetVar<uint32_t>(guardFirstMissionFlag, 891);
	self->SetVar<uint32_t>(guardMissionFlag, 320);
	self->SetVar<uint32_t>(brickLinkMissionIDFlag, 951);
}

void ZoneAgProperty::OnStartup(Entity* self) {
	LoadProperty(self);
}

void ZoneAgProperty::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	BasePropertyServer::RegisterMessages(registrar);
	registrar.Register<&ZoneAgProperty::OnPlayerLoaded>();
	registrar.Register<&ZoneAgProperty::OnFireEventServerSide>();
	registrar.Register<&ZoneAgProperty::OnTimerDone>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelPlaced>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelPickedUp>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelRemoved>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelRemovedWhileEquipped>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelRotated>();
	registrar.Register<&ZoneAgProperty::OnZonePropertyModelEquipped>();
}

void ZoneAgProperty::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	CheckForOwner(self);

	auto rented = self->GetVar<LWOOBJID>(u"PropertyOwner") == LWOOBJID_EMPTY;
	self->SetVar<bool>(u"rented", rented);

	if (!rented) {
		const auto numberOfPlayers = self->GetVar<int32_t>(u"numberOfPlayers");
		self->SetVar<int32_t>(u"numberOfPlayers", numberOfPlayers + 1);
	}

	if (Game::zoneManager->GetZone()->GetZoneID().GetMapID() == 1102) {
		GameMessages::Play2DAmbientSound ambientSound;
		ambientSound.target = player->GetObjectID();
		ambientSound.audioGUID = GUIDMaelstrom;
		ambientSound.SendToClient(player->GetSystemAddress());
		GameMessages::NotifyClientObject(self->GetObjectID(), u"maelstromSkyOn", 0, 0, LWOOBJID_EMPTY, "").Send(player->GetSystemAddress());

		self->SetNetworkVar(u"unclaimed", true);

		return;
	}

	BasePlayerLoaded(self, player);
}

void ZoneAgProperty::PropGuardCheck(Entity* self, Entity* player) {
	auto* missionComponent = player->GetComponent<MissionComponent>();
	if (missionComponent == nullptr)
		return;

	const auto state = missionComponent->GetMissionState(self->GetVar<uint32_t>(guardMissionFlag));
	const auto firstState = missionComponent->GetMissionState(self->GetVar<uint32_t>(guardFirstMissionFlag));

	if (firstState < eMissionState::COMPLETE || (state != eMissionState::COMPLETE && state != eMissionState::COMPLETE_READY_TO_COMPLETE))
		ActivateSpawner(self->GetVar<std::string>(PropertyMGSpawner));
}

void ZoneAgProperty::OnZoneLoadedInfo(Entity* self) {
	LoadProperty(self);
}

void ZoneAgProperty::LoadInstance(Entity* self) {
	SetGameVariables(self);

	for (auto* spawner : Game::zoneManager->GetSpawnersByName(self->GetVar<std::string>(InstancerSpawner))) {
		for (auto* spawnerNode : spawner->m_Info.nodes) {
			spawnerNode->config.Insert<std::string>(u"custom_script_server", R"(scripts\ai\GENERAL\L_INSTANCE_EXIT_TRANSFER_PLAYER_TO_LAST_NON_INSTANCE.lua)");
			spawnerNode->config.Insert<std::u16string>(u"transferText", u"SPIDER_QUEEN_EXIT_QUESTION");
		}
	}

	ActivateSpawner(self->GetVar<std::string>(InstancerSpawner));
}

void ZoneAgProperty::LoadProperty(Entity* self) {
	SetGameVariables(self);
	ActivateSpawner(self->GetVar<std::string>(LauncherSpawner));
	ActivateSpawner(self->GetVar<std::string>(MailboxSpawner));
}

void ZoneAgProperty::ProcessGroupObjects(Entity* self, const std::string& group) {
	// Hands the Spider Queen the first object of the group: the landing target casts her landing skill,
	// the mountain emitter plays her scream
	std::u16string varName;
	if (group == self->GetVar<std::string>(LandTargetGroup)) varName = u"LandingTarget";
	else if (group == self->GetVar<std::string>(SpiderScreamGroup)) varName = u"ScreamEmitter";
	else return;

	auto* const spiderBoss = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"SpiderBossID"));
	if (!spiderBoss) return;

	const auto objects = Game::entityManager->GetEntitiesInGroup(group);
	if (objects.empty()) {
		// Not spawned yet: look again shortly
		self->AddTimer("ProcessGroupObj_" + GeneralUtils::UTF16ToWTF8(varName), 0.3f);
		return;
	}

	spiderBoss->SetVar<LWOOBJID>(varName, objects.front()->GetObjectID());
}

void ZoneAgProperty::ProcessZoneVolumes(Entity* self) {
	// Tells the Spider Queen which of the arena's zone volumes each player walks into, so her rapid fire sweeps
	// start where the player is
	for (const auto& group : self->GetVar<std::vector<std::string>>(ZoneVolumesGroup)) {
		const auto volumes = Game::entityManager->GetEntitiesInGroup(group);
		if (volumes.empty()) {
			// Not spawned yet: look again shortly
			self->AddTimer("ProcessGroupObj_ZoneVolumes", 0.3f);
			return;
		}

		auto* const volume = volumes.front();
		if (volume->GetVar<bool>(u"spiderBossSensor")) continue; // already reporting
		volume->SetVar<bool>(u"spiderBossSensor", true);

		volume->AddCollisionPhantomCallback([zoneID = self->GetObjectID(), group](Entity* target) {
			auto* const zone = Game::entityManager->GetEntity(zoneID);
			if (!zone) return;
			auto* const spiderBoss = Game::entityManager->GetEntity(zone->GetVar<LWOOBJID>(u"SpiderBossID"));
			if (!spiderBoss) return;
			auto* const bossScript = dynamic_cast<BossSpiderQueenEnemyServer*>(spiderBoss->GetScript());
			if (bossScript) bossScript->OnZoneVolumeEntered(spiderBoss, target, group);
		});
	}
}

void ZoneAgProperty::SpawnSpots(Entity* self) {
	for (const auto& spot : self->GetVar<std::vector<std::string>>(ROFTargetsSpawner)) {
		ActivateSpawner(spot);
	}

	ActivateSpawner(self->GetVar<std::string>(LandTargetSpawner));
}

void ZoneAgProperty::KillSpots(Entity* self) {
	for (const auto& spot : self->GetVar<std::vector<std::string>>(ROFTargetsSpawner)) {
		DeactivateSpawner(spot);
	}

	for (const auto& groupName : self->GetVar<std::vector<std::string>>(ROFTargetsGroup)) {
		for (auto* spot : Game::entityManager->GetEntitiesInGroup(groupName)) {
			spot->Kill();
		}
	}

	DeactivateSpawner(self->GetVar<std::string>(LandTargetSpawner));
	for (auto* landTarget : Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(LandTargetSpawner))) {
		landTarget->Kill();
	}
}

void ZoneAgProperty::SpawnCrashedRocket(Entity* self) {
	for (const auto& rocket : self->GetVar<std::vector<std::string>>(SpiderRocketSpawner)) {
		ActivateSpawner(rocket);
	}
}

void ZoneAgProperty::KillCrashedRocket(Entity* self) {
	for (const auto& rocket : self->GetVar<std::vector<std::string>>(SpiderRocketSpawner)) {
		DeactivateSpawner(rocket);
		DestroySpawner(rocket);
	}
}

void ZoneAgProperty::StartMaelstrom(Entity* self, Entity* player) {
	ActivateSpawner(self->GetVar<std::string>(EnemiesSpawner));
	for (const auto& sensor : self->GetVar<std::vector<std::string>>(BossSensorSpawner)) {
		ActivateSpawner(sensor);
	}

	ActivateSpawner(self->GetVar<std::string>(FXManagerSpawner));
	ActivateSpawner(self->GetVar<std::string>(SpiderScreamSpawner));
	ActivateSpawner(self->GetVar<std::string>(SpiderEggsSpawner));
	ActivateSpawner(self->GetVar<std::string>(RocksSpawner));

	SpawnCrashedRocket(self);

	for (const auto& ambient : self->GetVar<std::vector<std::string>>(AmbientFXSpawner)) {
		DeactivateSpawner(ambient);
		DestroySpawner(ambient);
		ResetSpawner(ambient);
	}

	StartTornadoFx(self);

	if (player != nullptr) {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"maelstromSkyOn", 0, 0, LWOOBJID_EMPTY, "").Send(player->GetSystemAddress());
	}
}

uint32_t ZoneAgProperty::RetrieveSpawnerId(Entity* self, const std::string& spawner) {
	auto spawnerIDs = Game::zoneManager->GetSpawnersByName(spawner);
	if (spawnerIDs.empty())
		return 0;

	return spawnerIDs[0]->m_Info.spawnerID;
}

void ZoneAgProperty::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	BaseTimerDone(self, timerName);
}

void ZoneAgProperty::BaseTimerDone(Entity* self, const std::string& timerName) {
	if (timerName == "GuardFlyAway") {
		const auto zoneId = Game::zoneManager->GetZone()->GetWorldID();
		if (zoneId != 1150)
			return;

		const auto entities = Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(GuardGroup));
		if (entities.empty())
			return;

		auto* entity = entities[0];

		GameMessages::NotifyClientObject(Game::entityManager->GetZoneControlEntity()->GetObjectID(), u"GuardChat", 0, 0, entity->GetObjectID(), "").Send(UNASSIGNED_SYSTEM_ADDRESS);
		LoadProperty(self);

		self->AddTimer("KillGuard", 5);
	} else if (timerName == "KillGuard") {
		KillGuard(self);
	} else if (timerName == "tornadoOff") {
		for (auto* entity : Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(FXManagerGroup))) {
			auto* renderComponent = entity->GetComponent<RenderComponent>();
			if (renderComponent != nullptr) {
				renderComponent->StopEffect("TornadoDebris", false);
				renderComponent->StopEffect("TornadoVortex", false);
				renderComponent->StopEffect("silhouette", false);
			}
		}

		self->AddTimer("ShowVendor", 1.2f);
		self->AddTimer("ShowClearEffects", 2);
	} else if (timerName == "ShowClearEffects") {
		for (auto* entity : Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(FXManagerGroup))) {
			auto* renderComponent = entity->GetComponent<RenderComponent>();
			if (renderComponent != nullptr) {
				renderComponent->PlayEffect(-1, u"beamOn", "beam");
			}
		}

		self->AddTimer("killSpider", 2);
		self->AddTimer("turnSkyOff", 1.5f);
		self->AddTimer("killFXObject", 8);
	} else if (timerName == "turnSkyOff") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"SkyOff", 0, 0, LWOOBJID_EMPTY, "").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (timerName == "killSpider") {
		for (auto* entity : Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(EnemiesGroup))) {
			entity->Kill();
		}

		for (const auto& sensor : self->GetVar<std::vector<std::string>>(BossSensorSpawner)) {
			DeactivateSpawner(sensor);
			DestroySpawner(sensor);
		}

		DeactivateSpawner(self->GetVar<std::string>(SpiderEggsSpawner));
		DestroySpawner(self->GetVar<std::string>(SpiderEggsSpawner));

		DeactivateSpawner(self->GetVar<std::string>(RocksSpawner));
		DestroySpawner(self->GetVar<std::string>(RocksSpawner));

		KillSpots(self);
		KillCrashedRocket(self);

		DeactivateSpawner(self->GetVar<std::string>(SpiderScreamSpawner));
		DestroySpawner(self->GetVar<std::string>(SpiderScreamSpawner));

		for (auto* player : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::CHARACTER)) {
			GameMessages::Stop2DAmbientSound stopAmbientSound;
			stopAmbientSound.target = player->GetObjectID();
			stopAmbientSound.force = true;
			stopAmbientSound.audioGUID = GUIDMaelstrom;
			stopAmbientSound.SendToClient(player->GetSystemAddress());
			GameMessages::Play2DAmbientSound ambientSound;
			ambientSound.target = player->GetObjectID();
			ambientSound.audioGUID = GUIDPeaceful;
			ambientSound.SendToClient(player->GetSystemAddress());
		}
	} else if (timerName == "ShowVendor") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"vendorOn", 0, 0, LWOOBJID_EMPTY, "").Send(UNASSIGNED_SYSTEM_ADDRESS);
		for (const auto& ambient : self->GetVar<std::vector<std::string>>(AmbientFXSpawner)) {
			ActivateSpawner(ambient);
		}
	} else if (timerName == "BoundsVisOn") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"boundsAnim", 0, 0, LWOOBJID_EMPTY, "").Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (timerName == "runPlayerLoadedAgain") {
		CheckForOwner(self);
	} else if (timerName == "pollTornadoFX") {
		StartTornadoFx(self);
	} else if (timerName == "killFXObject") {
		for (auto* entity : Game::entityManager->GetEntitiesInGroup(self->GetVar<std::string>(FXManagerGroup))) {
			auto* renderComponent = entity->GetComponent<RenderComponent>();
			if (renderComponent != nullptr) {
				renderComponent->StopEffect("beam");
			}
		}

		DestroySpawner(self->GetVar<std::string>(FXManagerSpawner));

		self->SetVar<bool>(u"FXObjectGone", true);
	} else if (timerName == "ProcessGroupObj_LandingTarget") {
		ProcessGroupObjects(self, self->GetVar<std::string>(LandTargetGroup));
	} else if (timerName == "ProcessGroupObj_ScreamEmitter") {
		ProcessGroupObjects(self, self->GetVar<std::string>(SpiderScreamGroup));
	} else if (timerName == "ProcessGroupObj_ZoneVolumes") {
		ProcessZoneVolumes(self);
	}
}

void ZoneAgProperty::OnZonePropertyRented(Entity* self, Entity* player) {
	BaseZonePropertyRented(self, player);

	auto* const flagComponent = player->GetComponent<FlagComponent>();
	if (flagComponent == nullptr)
		return;

	flagComponent->SetFlag(108, true);
}

void ZoneAgProperty::OnZonePropertyModelPlaced(Entity* self, GameMessages::ZonePropertyModelPlaced& msg) {
	[[maybe_unused]] Entity* player = msg.player;
	auto* const flagComponent = player->GetComponent<FlagComponent>();
	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (!flagComponent->GetFlag(101)) {
		BaseZonePropertyModelPlaced(self, player);
		flagComponent->SetFlag(101, true);
		if (missionComponent->GetMissionState(871) == eMissionState::ACTIVE) {
			self->SetNetworkVar<std::u16string>(u"Tooltip", u"AnotherModel");
		}

	} else if (!flagComponent->GetFlag(102)) {
		flagComponent->SetFlag(102, true);
		if (missionComponent->GetMissionState(871) == eMissionState::ACTIVE) {
			self->SetNetworkVar<std::u16string>(u"Tooltip", u"TwoMoreModels");
		}

	} else if (!flagComponent->GetFlag(103)) {
		flagComponent->SetFlag(103, true);
	} else if (!flagComponent->GetFlag(104)) {
		flagComponent->SetFlag(104, true);
		self->SetNetworkVar<std::u16string>(u"Tooltip", u"TwoMoreModelsOff");
	} else if (self->GetVar<std::string>(u"tutorial") == "place_model") {
		self->SetVar<std::string>(u"tutorial", "");
		self->SetNetworkVar<std::u16string>(u"Tooltip", u"PutAway");
	}
}

void ZoneAgProperty::OnZonePropertyModelPickedUp(Entity* self, GameMessages::ZonePropertyModelPickedUp& msg) {
	[[maybe_unused]] Entity* player = msg.player;
	auto* const flagComponent = player->GetComponent<FlagComponent>();
	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (!flagComponent->GetFlag(109)) {
		flagComponent->SetFlag(109, true);
		if (missionComponent->GetMissionState(891) == eMissionState::ACTIVE && !flagComponent->GetFlag(110)) {
			self->SetNetworkVar<std::u16string>(u"Tooltip", u"Rotate");
		}
	}
}

void ZoneAgProperty::OnZonePropertyModelRemoved(Entity* self, GameMessages::ZonePropertyModelRemoved& msg) {
	[[maybe_unused]] Entity* player = msg.player;
	auto* const flagComponent = player->GetComponent<FlagComponent>();
	flagComponent->SetFlag(111, true);
}

void ZoneAgProperty::OnZonePropertyModelRemovedWhileEquipped(Entity* self, GameMessages::ZonePropertyModelRemovedWhileEquipped& msg) {
	[[maybe_unused]] Entity* player = msg.player;
	GameMessages::ZonePropertyModelRemoved removed;
	removed.player = player;
	ZoneAgProperty::OnZonePropertyModelRemoved(self, removed);
}

void ZoneAgProperty::OnZonePropertyModelRotated(Entity* self, GameMessages::ZonePropertyModelRotatedEvent& event) {
	[[maybe_unused]] Entity* player = event.IsFromClient() ? event.sender : Game::entityManager->GetEntity(event.msg.playerID);
	auto* const flagComponent = player->GetComponent<FlagComponent>();
	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (!flagComponent->GetFlag(110)) {
		flagComponent->SetFlag(110, true);

		if (missionComponent->GetMissionState(891) == eMissionState::ACTIVE) {
			self->SetNetworkVar<std::u16string>(u"Tooltip", u"PlaceModel");
			self->SetVar<std::string>(u"tutorial", "place_model");
		}
	}
}

void ZoneAgProperty::OnZonePropertyModelEquipped(Entity* self, GameMessages::ZonePropertyModelEquippedEvent& event) {
	self->SetNetworkVar<std::u16string>(u"PlayerAction", u"ModelEquipped");
}

void ZoneAgProperty::OnZonePropertyEditBegin(Entity* self) {
	self->SetNetworkVar<std::u16string>(u"PlayerAction", u"Enter");
}

void ZoneAgProperty::OnZonePropertyEditEnd(Entity* self) {
	self->SetNetworkVar<std::u16string>(u"PlayerAction", u"Exit");
}

void ZoneAgProperty::OnPlayerExit(Entity* self) {
	// TODO: Destroy stuff
}

void ZoneAgProperty::RemovePlayerRef(Entity* self) {
	// TODO: Destroy stuff
}

void ZoneAgProperty::BaseOnFireEventServerSide(Entity* self, Entity* sender, std::string args) {
	if (args == "propertyRented") {
		const auto playerId = self->GetVar<LWOOBJID>(u"playerID");
		auto* player = Game::entityManager->GetEntity(playerId);
		if (player == nullptr)
			return;

		OnZonePropertyRented(self, player);
	} else if (args == "RetrieveZoneData") {
		self->SetVar<LWOOBJID>(u"SpiderBossID", sender->GetObjectID());
		sender->SetVar<int32_t>(u"SpiderEggNetworkID", RetrieveSpawnerId(self, self->GetVar<std::string>(SpiderEggsSpawner)));

		std::vector<uint32_t> table;

		for (const auto& target : self->GetVar<std::vector<std::string>>(ROFTargetsSpawner)) {
			table.push_back(RetrieveSpawnerId(self, target));
		}

		ROFTargetGroupIdTable = table;

		ProcessGroupObjects(self, self->GetVar<std::string>(LandTargetGroup));
		ProcessGroupObjects(self, self->GetVar<std::string>(SpiderScreamGroup));
		ProcessZoneVolumes(self);
	} else if (args == "CheckForPropertyOwner") {
		sender->SetNetworkVar<std::string>(u"PropertyOwnerID", std::to_string(self->GetVar<LWOOBJID>(u"PropertyOwner")));
	} else if (args == "ClearProperty") {
		const auto playerId = self->GetVar<LWOOBJID>(u"playerID");
		auto* player = Game::entityManager->GetEntity(playerId);
		if (player == nullptr)
			return;

		auto* const flagComponent = player->GetComponent<FlagComponent>();
		if (flagComponent) flagComponent->SetFlag(self->GetVar<int32_t>(defeatedProperyFlag), true);
		GameMessages::NotifyClientObject(self->GetObjectID(), u"PlayCinematic", 0, 0, LWOOBJID_EMPTY, destroyedCinematic).Send(UNASSIGNED_SYSTEM_ADDRESS);

		self->AddTimer("tornadoOff", 0.5f);
	}
}

void ZoneAgProperty::NotifyDie(Entity* self) {
	// TODO
}
