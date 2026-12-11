#include "CastleDefenseServer.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"

#include <algorithm>
#include <cmath>

namespace {
	// The countdown to the next game, sent to the clients (param2 2) and kept on the zone control object
	constexpr const char16_t* CountdownVariable = u"tCountdown";
	constexpr const char16_t* FirstTimeDoneVariable = u"firstTimeDone";
	// The war horn played for every player as a game starts
	constexpr const char* WarHornGUID = "{ca36045d-89df-4e96-a317-1e152d226b69}";

	std::string TeamName(const size_t teamNumber) {
		return "Team" + std::to_string(teamNumber);
	}

	bool IsBuilt(const Entity& wall) {
		const auto* const quickBuild = wall.GetComponent<QuickBuildComponent>();
		return quickBuild && quickBuild->GetState() == eQuickBuildState::COMPLETED;
	}

	void Erase(std::vector<LWOOBJID>& list, const LWOOBJID id) {
		const auto it = std::ranges::find(list, id);
		if (it != list.end()) list.erase(it);
	}
}

void CastleDefenseServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	ActivityManager::RegisterMessages(registrar);
	registrar.Register<&CastleDefenseServer::OnZoneLoadedInfo>();
	registrar.Register<&CastleDefenseServer::OnPlayerLoaded>();
	registrar.Register<&CastleDefenseServer::OnPlayerAddedToLocalTeam>();
	registrar.Register<&CastleDefenseServer::OnPlayerExit>();
	registrar.Register<&CastleDefenseServer::OnFireEventServerSide>();
	registrar.Register<&CastleDefenseServer::OnMessageBoxResponse>();
}

int32_t CastleDefenseServer::GetSuperShotCount(const Entity* self, const LWOOBJID player) {
	const auto& superShots = GetGame(self).superShots;
	const auto it = superShots.find(player);
	return it != superShots.end() ? it->second : 0;
}

void CastleDefenseServer::OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg) {
	self->SetNetworkVar<int32_t>(NumberOfPlayersVariable, msg.maxPlayersSoft);
}

void CastleDefenseServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	auto* const player = event.sender;
	if (!player) return;

	UpdatePlayer(self, player->GetObjectID());
	ResetStats(player);

	auto& game = GetGame(self);
	game.queueingChar = true;
	game.players.push_back(player->GetObjectID());
	game.queuedPlayers.push_back(player->GetObjectID());
}

void CastleDefenseServer::OnPlayerAddedToLocalTeam(Entity* self, GameMessages::PlayerAddedToLocalTeam& msg) {
	auto& game = GetGame(self);
	const auto teamNumber = static_cast<size_t>(msg.iTeamID) + 1;
	if (game.teams.size() < teamNumber) game.teams.resize(teamNumber);
	game.teams[teamNumber - 1].push_back(msg.playerID);

	// Spawn at the team's points
	auto* const player = Game::entityManager->GetEntity(msg.playerID);
	if (player) SetPlayerSpawnPoints(self, player);
}

void CastleDefenseServer::OnPlayerExit(Entity* self, GameMessages::PlayerExit& msg) {
	auto* const player = msg.player;
	if (!player) return;

	FireClientEvent(self, u"StopCD_UI", -1, player);

	auto& game = GetGame(self);
	Erase(game.players, player->GetObjectID());
	Erase(game.queuedPlayers, player->GetObjectID());

	UpdatePlayer(self, player->GetObjectID(), true);

	const auto numPlayers = self->GetNetworkVar<int32_t>(NumberOfPlayersVariable);
	self->SetNetworkVar<int32_t>(NumberOfPlayersVariable, numPlayers - 1);

	if (game.queueingChar) ProcessPlayerCount(self);
}

// A player restarting into a new game, by choice or not
void CastleDefenseServer::ProcessReturningPlayer(Entity* self, Entity* player) {
	RemoveActivityItems(player);
	auto& game = GetGame(self);
	game.teamScores.clear();
	game.queueingChar = true;

	// Rebuild the walls
	for (size_t team = 1; team <= game.teams.size(); team++) {
		for (auto* const wall : Game::entityManager->GetEntitiesInGroup(TeamName(team))) {
			if (wall && !IsBuilt(*wall)) wall->OnFireEventServerSide(self, "Rebuild");
		}
	}

	game.queuedPlayers.push_back(player->GetObjectID());
	FireClientEvent(self, u"StopCD_UI", -1, player);
	FireClientEvent(self, u"Show_Startup", -1, player);
	RestartPlayer(self, player);
}

// The players answering the exit or play again boxes
void CastleDefenseServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	auto* const sender = event.sender;
	if (!sender) return;
	const auto& identifier = event.msg.identifier;
	const auto button = event.msg.iButton;

	if (identifier == u"Exit_Question" && button == 1) {
		ResetStats(sender);
		RemoveActivityItems(sender);
		TransferToLastNonInstance(sender);
	} else if (identifier == u"Win_Window") {
		if (button == 1) {
			ProcessReturningPlayer(self, sender);
		} else if (button == 0) {
			if (self->GetVar<int32_t>(CountdownVariable) > 0) {
				RemoveActivityItems(sender);
				ResetStats(sender);
				TransferToLastNonInstance(sender);
			}
		}
	} else if (identifier == u"ActivityCloseButtonPressed" && button == -1) {
		// The activity's close button, the 'x' in the top right
		ExitBox(self, sender);
	}
}

void CastleDefenseServer::ExitBox(Entity* self, Entity* player) {
	GameMessages::DisplayMessageBox messageBox;
	messageBox.target = player->GetObjectID();
	messageBox.bShow = true;
	messageBox.imageID = 1;
	messageBox.text = u"Are you sure you want to exit?";
	messageBox.callbackClient = self->GetObjectID();
	messageBox.identifier = u"Exit_Question";
	messageBox.Send(player->GetSystemAddress());
}

// Takes one cannonball from the player, if they have any
void CastleDefenseServer::RemoveActivityItems(Entity* player) {
	auto* const inventory = player->GetComponent<InventoryComponent>();
	if (inventory && inventory->GetLotCount(CannonballLOT) >= 1) inventory->RemoveItem(CannonballLOT, 1, eInventoryType::ALL);
}

// Starts the game once every player expected has said they are ready
void CastleDefenseServer::ProcessPlayerCount(Entity* self) {
	const auto& game = GetGame(self);
	if (static_cast<int32_t>(game.queuedPlayers.size()) >= self->GetNetworkVar<int32_t>(NumberOfPlayersVariable)) {
		self->SetNetworkVar<bool>(u"Pop_State", true);
		ActivityTimerStopAllTimers(self);
		ActivityTimerStart(self, "StartDelay", 3.0f, 3.0f);
	}
}

void CastleDefenseServer::OnActivityTimerUpdate(Entity* self, const std::string& name, float_t, float_t) {
	auto& game = GetGame(self);
	if (name == "printScore" && !game.gameOver) {
		for (const auto& [teamName, score] : game.teamScores) {
			FireClientEvent(self, GeneralUtils::ASCIIToUTF16(teamName), score.limitPercent);
		}
	} else if (name == "calculateScore" && !game.gameOver) {
		CalculateScoreTally(self);
	} else if (name == "printTimeCountdown") {
		auto countdown = self->GetVar<int32_t>(CountdownVariable);
		FireClientEvent(self, GeneralUtils::to_u16string(countdown), 2);

		// The countdown over, the next game is forced on
		countdown--;
		if (countdown <= 0) {
			ActivityTimerStop(self, "printTimeCountdown");
			self->SetVar<int32_t>(CountdownVariable, 0);
			StartIdlePlayers(self);
		} else {
			self->SetVar<int32_t>(CountdownVariable, countdown);
		}
	}
}

// Every player who has not said they are ready for the next game is put into it
void CastleDefenseServer::StartIdlePlayers(Entity* self) {
	const auto players = GetGame(self).players;
	for (const auto playerID : players) {
		const auto& queued = GetGame(self).queuedPlayers;
		if (std::ranges::find(queued, playerID) != queued.end()) continue;

		auto* const idlePlayer = Game::entityManager->GetEntity(playerID);
		if (!idlePlayer) continue;
		// Close the play again box
		GameMessages::DisplayMessageBox messageBox;
		messageBox.target = playerID;
		messageBox.bShow = false;
		messageBox.identifier = u"Win_Window";
		messageBox.Send(idlePlayer->GetSystemAddress());
		ProcessReturningPlayer(self, idlePlayer);
	}
}

void CastleDefenseServer::OnActivityTimerDone(Entity* self, const std::string& name) {
	if (name == "StartDelay") {
		ActivityTimerStart(self, "PlaySpawnSound", 3.0f, 3.0f);
		self->SetNetworkVar<bool>(u"Show_Countdown", true);
	} else if (name == "PlaySpawnSound") {
		// The war horn
		for (const auto playerID : GetGame(self).players) {
			if (!Game::entityManager->GetEntity(playerID)) continue;
			GameMessages::PlayNDAudioEmitter(playerID, WarHornGUID).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}
		StartGame(self);
		FireClientEvent(self, u"StartCD_UI", -1);
	}
}

// Full health, armor and imagination
void CastleDefenseServer::ResetStats(Entity* player) {
	auto* const destroyable = player->GetComponent<DestroyableComponent>();
	if (!destroyable) return;
	destroyable->SetHealth(destroyable->GetMaxHealth());
	destroyable->SetArmor(destroyable->GetMaxArmor());
	destroyable->SetImagination(destroyable->GetMaxImagination());
	Game::entityManager->SerializeEntity(player);
}

void CastleDefenseServer::StartGame(Entity* self) {
	auto& game = GetGame(self);
	for (const auto playerID : game.players) {
		auto* const player = Game::entityManager->GetEntity(playerID);
		if (!player) continue;

		UpdatePlayer(self, playerID);
		ResetStats(player);

		// The activity's cost, taken once
		if (!self->GetVar<bool>(FirstTimeDoneVariable)) TakeActivityCost(self, playerID);
	}

	self->SetVar<bool>(FirstTimeDoneVariable, true);

	game.queuedPlayers.clear();
	game.gameOver = false;
	game.queueingChar = false;

	self->SetNetworkVar<bool>(u"Start_Message", true);

	// The scores build up every second
	ActivityTimerStart(self, "calculateScore", 1.0f);
	ActivityTimerStart(self, "printScore", 1.0f);
}

void CastleDefenseServer::RestartPlayer(Entity* self, Entity* player) {
	if (auto* const destroyable = player->GetComponent<DestroyableComponent>()) destroyable->Resurrect();
	SetPlayerSpawnPoints(self, player);
}

// Each team scores a point for each of its walls that is built
void CastleDefenseServer::CalculateScoreTally(Entity* self) {
	auto& game = GetGame(self);
	for (size_t team = 1; team <= game.teams.size(); team++) {
		const auto teamName = TeamName(team);
		int32_t currentScore = 0;
		const auto it = game.teamScores.find(teamName);
		if (it != game.teamScores.end()) currentScore = it->second.score;

		int32_t scoreTally = 0;
		for (const auto* const wall : Game::entityManager->GetEntitiesInGroup(teamName)) {
			if (wall && IsBuilt(*wall)) scoreTally++;
		}

		currentScore += scoreTally;
		const auto limitPercent = static_cast<int32_t>(std::ceil(100.0 * (static_cast<double>(currentScore) / ScoreLimit)));
		game.teamScores[teamName] = { currentScore, limitPercent };
	}

	WinCheck(self);
}

void CastleDefenseServer::WinCheck(Entity* self) {
	auto& game = GetGame(self);
	if (game.gameOver) return;

	std::vector<std::string> winningTeams;
	for (const auto& [teamName, score] : game.teamScores) {
		if (score.limitPercent >= 100) winningTeams.push_back(teamName);
	}
	if (winningTeams.empty()) return;

	const std::string message = winningTeams.size() > 1 ? "TIE!!!  Play Again?" : winningTeams.front() + " WINS!!!  Play Again?";
	for (const auto playerID : game.players) {
		auto* const player = Game::entityManager->GetEntity(playerID);
		if (!player) continue;
		GameMessages::DisplayMessageBox messageBox;
		messageBox.target = playerID;
		messageBox.bShow = true;
		messageBox.text = GeneralUtils::ASCIIToUTF16(message);
		messageBox.callbackClient = self->GetObjectID();
		messageBox.identifier = u"Win_Window";
		messageBox.Send(player->GetSystemAddress());
	}

	game.gameOver = true;
	game.superShots.clear();
	ActivityTimerStopAllTimers(self);

	// A countdown for the answers
	self->SetVar<int32_t>(CountdownVariable, WinCountdown);
	ActivityTimerStart(self, "printTimeCountdown", 1.0f);
}

// To the player's point: Spawn<team>_<place in the team>
void CastleDefenseServer::SetPlayerSpawnPoints(Entity* self, Entity* player) {
	const auto& teams = GetGame(self).teams;
	size_t teamNumber = 0;
	size_t offset = 0;
	for (size_t team = 0; team < teams.size() && teamNumber == 0; team++) {
		const auto it = std::ranges::find(teams[team], player->GetObjectID());
		if (it == teams[team].end()) continue;
		teamNumber = team + 1;
		offset = static_cast<size_t>(it - teams[team].begin()) + 1;
	}

	const auto pointGroup = "Spawn" + std::to_string(teamNumber) + "_" + std::to_string(offset);
	for (const auto* const spawnObject : Game::entityManager->GetEntitiesInGroup(pointGroup)) {
		if (!spawnObject) continue;
		GameMessages::Teleport(player->GetObjectID(), spawnObject->GetPosition(), spawnObject->GetRotation(), true).SendToClient(player->GetSystemAddress());
		break;
	}
}

void CastleDefenseServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	const auto args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	if (args == "CheckPlayerCount") {
		ProcessPlayerCount(self);
		return;
	}

	// The super shot table, by the object the event names
	const auto sender = event.msg.senderID;
	auto& superShots = GetGame(self).superShots;
	if (args == "incSuperShotTbl") {
		auto it = superShots.find(sender);
		if (it != superShots.end()) {
			it->second = std::min(it->second + 1, MaxSuperShot);
		} else {
			superShots[sender] = 1;
		}
	} else if (args == "resetSuperShotTbl") {
		auto it = superShots.find(sender);
		if (it != superShots.end()) it->second = 0;
	}
}

void CastleDefenseServer::OnPlayerResurrected(Entity* self, Entity* player) {
	ProcessPlayerCount(self);
}

// FireEventClientSide from the zone control object: to one player, or everyone
void CastleDefenseServer::FireClientEvent(Entity* self, const std::u16string& args, const int32_t param2, const Entity* player) {
	GameMessages::FireEventClientSide fireEvent(self->GetObjectID(), args, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
	fireEvent.param2 = param2;
	fireEvent.Send(player ? player->GetSystemAddress() : UNASSIGNED_SYSTEM_ADDRESS);
}

void CastleDefenseServer::TransferToLastNonInstance(Entity* player) {
	auto* const character = player->GetCharacter();
	auto* const characterComponent = player->GetComponent<CharacterComponent>();
	if (character && characterComponent) characterComponent->SendToZone(character->GetLastNonInstanceZoneID());
}
